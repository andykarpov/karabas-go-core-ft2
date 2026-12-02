/* Ф3: the voice engine of the FT2 core: 64 voices (32 channels + 32 fade-out copies) mixed into 16-bit stereo,
   bit for bit as the C model src/fw/kg_vmodel.c (the bench src/sim/tb_voice.cpp compares them sample by sample).
   docs/PLAN.md "Ф3 — ход работ"; the CPU side src/fw/kg_vmix.h.

   The CPU window (byte offset adr[12:0]): 0x0000..0x0FFF 32 blocks of 32 words (kg_vreg_t: voice x 32 + word),
   a shadow RAM the CPU writes during a tick; 0x1000.. the controls: STOP (W: the channel, immediate), COMMIT (W:
   the samples of the tick just written: the blocks are pending), CTRL (W: bit 0 run), LATE, SMP, STAT, UNDER, MAXCLK
   (R). A sample: when run, room in the output FIFO and not hold. At its start the stops written are applied (the
   channel and its copy off) and the tick counted: a boundary with a commit pending applies the blocks (merged into
   the pass over the voices: a channel voice i first goes to its target gains (ft2-clone resetRampVolumes), then
   its flags: FORK copies the running voice into i + 32 with a fade, STOP, TRIGGER, DELTA, GAIN; the flags word is
   cleared); no commit at a boundary: LATE counts, the voices play on. The interrupt = run and nothing pending
   (raised when a boundary sample is done; COMMIT drops it). A write while a sample is made acts from the next one.

   A voice: the two taps (forward: pos, pos + 1; ping-pong backwards: the mirrored ls + end - pos and the one below)
   from a buffer of two SDRAM lines of 32 bytes per voice (slot = line bit 0: two neighbouring lines always fit),
   a line read on a miss (8-word burst, the voice waits); linear interpolation by the top 16 bits of the fraction;
   gains 16.16 (ramp: + dgain per sample, the target at its end); the loop wrap by end - ll + (ov mod ll) and the
   parity of ov / ll + 1 (one compare in the usual case, else a 32-step divider). Out: the sum >> 2, saturated, into
   a FIFO of 16 samples taken by the 48 kHz strobe (the engine runs ahead: the peaks of a tick boundary spread over
   the next samples; UNDER counts a strobe with the FIFO empty while running). */
module ft2_voice (
	input  wire        clk,
	input  wire        reset,
	// the CPU: one-clock writes, the controls read registered (the value of the clock before)
	input  wire        cpu_we,
	input  wire [12:2] cpu_adr,
	input  wire [31:0] cpu_dat,
	output reg  [31:0] cpu_q,
	output wire        irq,
	// the 48 kHz strobe (one clock) and the output
	input  wire        smp_stb,
	output reg  signed [15:0] pcm_l,
	output reg  signed [15:0] pcm_r,
	output reg         pcm_t,
	// the SDRAM: a wishbone read master, a burst of 8 words = one line
	output reg         m_cyc,
	output reg  [24:2] m_adr,
	output wire [2:0]  m_cti,
	input  wire        m_ack,
	input  wire [31:0] m_dat,
	// the bench
	input  wire        hold,
	output reg         o_vld,
	output reg  signed [15:0] o_l,
	output reg  signed [15:0] o_r,
	output wire        busy
);

// ------------------------------------------------------------------ the controls

wire w_ctl = cpu_we & cpu_adr[12];
wire w_stop = w_ctl & (cpu_adr[11:2] == 10'd0);
wire w_commit = w_ctl & (cpu_adr[11:2] == 10'd1);
wire w_run = w_ctl & (cpu_adr[11:2] == 10'd2);

reg run = 1'b0, pending = 1'b0, armed = 1'b0;
reg [31:0] pend_len = 32'd0, tick_left = 32'd0, late = 32'd0, nsmp = 32'd0, under = 32'd0;
reg [15:0] clk_n = 16'd0, clk_max = 16'd0;
reg [31:0] stopm = 32'd0;
reg [63:0] on = 64'd0;
reg bnd = 1'b0;                       // this sample is a tick boundary (the blocks are applied)

assign irq = run & ~pending;

always @(posedge clk)
	case (cpu_adr[4:2])
	3'd3: cpu_q <= late;
	3'd4: cpu_q <= nsmp;
	3'd5: cpu_q <= { 29'd0, run, pending, irq };
	3'd6: cpu_q <= under;
	3'd7: cpu_q <= { 16'd0, clk_max };
	default: cpu_q <= 32'd0;
	endcase

// ------------------------------------------------------------------ memories

// the shadow blocks: port A the CPU, port B the engine (reads, clears the flags word)
(* ram_style = "block" *) reg [31:0] sh [0:1023];
reg [9:0] sha;
reg shwe;
reg [31:0] shq;
always @(posedge clk)
	if (cpu_we & ~cpu_adr[12]) sh[cpu_adr[11:2]] <= cpu_dat;
always @(posedge clk) begin
	if (shwe) sh[sha] <= 32'd0;
	shq <= sh[sha];
end

// the voice state: one word of 465 bits a voice (read by the voice number every clock)
localparam SW = 465;
(* ram_style = "block" *) reg [SW-1:0] st [0:63];
reg [5:0] v = 6'd0;                   // the voice
reg st_we;
reg [5:0] st_wa;
reg [SW-1:0] st_wd;
reg [SW-1:0] st_q;
always @(posedge clk) begin
	if (st_we) st[st_wa] <= st_wd;
	st_q <= st[v];
end

// the line buffers: voice x 2 slots x 8 words; port A: the burst writes, the copy writes, the lower tap; port B:
// the upper tap, the copy reads
(* ram_style = "block" *) reg [31:0] lb [0:1023];
reg [9:0] lba, lbb;
reg lbwe;
reg [31:0] lbwd, lbqa, lbqb;
always @(posedge clk) begin
	if (lbwe) lb[lba] <= lbwd;
	lbqa <= lb[lba];
end
always @(posedge clk)
	lbqb <= lb[lbb];

// ------------------------------------------------------------------ the voice being made

reg        c_is16, c_back;
reg [1:0]  c_loop;                    // 0 none, 1 forward, 2 ping-pong
reg        c_tv0, c_tv1;              // the line slots: valid, line (address bits 24..5)
reg [19:0] c_tg0, c_tg1;
reg [24:0] c_base;
reg [31:0] c_end, c_ls, c_ll, c_pos, c_frac, c_dlo;
reg [15:0] c_dhi;
reg signed [35:0] c_gl, c_gr;         // 16.16 of the gain unit
reg signed [31:0] c_dgl, c_dgr;
reg [16:0] c_tl, c_tr;
reg [15:0] c_ramp;

wire [SW-1:0] st_pack = { c_is16, c_loop, c_back, c_tv0, c_tv1, c_tg0, c_tg1, c_base, c_end, c_ls, c_ll, c_pos,
                          c_frac, c_dhi, c_dlo, c_gl, c_gr, c_dgl, c_dgr, c_tl, c_tr, c_ramp };
wire        u_is16, u_back, u_tv0, u_tv1;
wire [1:0]  u_loop;
wire [19:0] u_tg0, u_tg1;
wire [24:0] u_base;
wire [31:0] u_end, u_ls, u_ll, u_pos, u_frac, u_dlo, u_dgl, u_dgr;
wire [15:0] u_dhi, u_ramp;
wire [35:0] u_gl, u_gr;
wire [16:0] u_tl, u_tr;
assign { u_is16, u_loop, u_back, u_tv0, u_tv1, u_tg0, u_tg1, u_base, u_end, u_ls, u_ll, u_pos,
         u_frac, u_dhi, u_dlo, u_gl, u_gr, u_dgl, u_dgr, u_tl, u_tr, u_ramp } = st_q;

// ------------------------------------------------------------------ the sequencer

localparam [4:0] S_IDLE = 0, S_LOAD = 1, S_STATE = 2, S_AW = 3, S_ACLR = 4, S_AWAIT = 5,
	S_R0 = 6, S_R1 = 7, S_R2 = 8, S_R3 = 9, S_R4 = 10, S_R5 = 11, S_R6 = 12, S_R7 = 13, S_R8 = 14,
	S_A0 = 15, S_A1 = 16, S_A2 = 17, S_DIV = 18, S_WB = 19, S_NEXT = 20, S_FIN = 21, S_FETCH = 22;
reg [4:0] state = S_IDLE;
assign busy = state != S_IDLE;

// the output FIFO
reg [31:0] fifo [0:15];
reg [4:0] fw = 5'd0, fr = 5'd0;
wire room = (fw - fr) != 5'd16;

// the apply sequence: the words of a block in the order they are taken (the fork first: it copies the voice as
// it is; the gain words after the ramp)
reg [4:0] ak;                         // 0..17: the word read at k, the word of k - 1 taken
reg [7:0] af;                         // the flags
function [4:0] aword(input [4:0] k);
	case (k)
	5'd0: aword = 5'd15; 5'd1: aword = 5'd16; 5'd2: aword = 5'd17;
	5'd3: aword = 5'd1;  5'd4: aword = 5'd2;  5'd5: aword = 5'd3;  5'd6: aword = 5'd4;  5'd7: aword = 5'd5;
	5'd8: aword = 5'd6;  5'd9: aword = 5'd7;  5'd10: aword = 5'd14;
	5'd11: aword = 5'd8; 5'd12: aword = 5'd9; 5'd13: aword = 5'd10; 5'd14: aword = 5'd11; 5'd15: aword = 5'd12;
	default: aword = 5'd13;
	endcase
endfunction
wire [4:0] aw_prev = aword(ak - 5'd1);
reg signed [31:0] a_fdl, a_fdr, a_dgl;
reg [16:0] a_g0l, a_g0r;

// the fork copy of the line buffers: 16 words, v -> v + 32
reg cp_on, cp_wv;
reg [4:0] cp_r;
reg [3:0] cp_w;

// the render
reg [31:0] r_i0;
reg [24:0] r_alo, r_ahi, r_alast;
reg        f_slot;
reg [19:0] f_line;
reg [2:0]  beat;
reg signed [16:0] mul_a, mul_b;
reg signed [33:0] prod;
reg signed [15:0] s0_r;
reg signed [17:0] smp, gl18, gr18;
reg signed [35:0] pl, pr;
reg signed [25:0] acc_l, acc_r;
reg [31:0] r_p, r_ov, r_lb;
reg        r_lt;
reg [32:0] d_rem;
reg [31:0] d_q, d_n;
reg [5:0]  d_i;

assign m_cti = (beat == 3'd7) ? 3'b111 : 3'b010;

// the taps: 16-bit = the half by address bit 1, 8-bit = the byte x 256
function signed [15:0] tap(input [31:0] w, input [1:0] a, input is16);
	if (is16) tap = a[1] ? w[31:16] : w[15:0];
	else case (a)
		2'd0: tap = { w[7:0], 8'd0 };
		2'd1: tap = { w[15:8], 8'd0 };
		2'd2: tap = { w[23:16], 8'd0 };
		default: tap = { w[31:24], 8'd0 };
	endcase
endfunction

wire [32:0] fsum = { 1'b0, c_frac } + { 1'b0, c_dlo };
wire [31:0] p_next = c_pos + { 16'd0, c_dhi } + { 31'd0, fsum[32] };
wire [25:0] sum_l = acc_l >>> 2, sum_r = acc_r >>> 2;
wire signed [15:0] sat_l = (sum_l[25:15] == 11'h000 || sum_l[25:15] == 11'h7FF) ? sum_l[15:0] : (sum_l[25] ? 16'sh8000 : 16'sh7FFF);
wire signed [15:0] sat_r = (sum_r[25:15] == 11'h000 || sum_r[25:15] == 11'h7FF) ? sum_r[15:0] : (sum_r[25] ? 16'sh8000 : 16'sh7FFF);
wire [32:0] d_try = { d_rem[31:0], d_n[31] } - { 1'b0, c_ll };

// the memory ports by the state
always @(*) begin
	sha = (state == S_AW) ? { v[4:0], aword(ak) } : { v[4:0], 5'd0 };
	shwe = state == S_ACLR;
	st_we = 1'b0; st_wa = v; st_wd = st_pack;
	if (state == S_AW && ak == 5'd3 && af[7] && on[v]) begin   // the fork: the copy of the voice, fading to 0
		st_we = 1'b1; st_wa = { 1'b1, v[4:0] };
		st_wd = { c_is16, c_loop, c_back, c_tv0, c_tv1, c_tg0, c_tg1, c_base, c_end, c_ls, c_ll, c_pos,
		          c_frac, c_dhi, c_dlo, c_gl, c_gr, a_fdl, a_fdr, 17'd0, 17'd0, shq[15:0] };
	end
	if (state == S_WB) st_we = 1'b1;
	if (state == S_FETCH) begin lba = { v, f_slot, beat }; lbwe = m_ack; lbwd = m_dat; end
	else if (cp_wv) begin lba = { 1'b1, v[4:0], cp_w }; lbwe = 1'b1; lbwd = lbqb; end
	else begin lba = { v, r_alo[5], r_alo[4:2] }; lbwe = 1'b0; lbwd = m_dat; end
	lbb = cp_on ? { v, cp_r[3:0] } : { v, r_ahi[5], r_ahi[4:2] };
end

always @(posedge clk) begin
	o_vld <= 1'b0;
	if (state != S_IDLE && clk_n != 16'hFFFF) clk_n <= clk_n + 16'd1;

	// the output
	if (smp_stb) begin
		pcm_t <= ~pcm_t;
		if (fw != fr) begin { pcm_l, pcm_r } <= fifo[fr[3:0]]; fr <= fr + 5'd1; end
		else if (run) under <= under + 32'd1;
		else begin pcm_l <= 16'sd0; pcm_r <= 16'sd0; end
	end

	// the fork copy (runs beside the apply)
	cp_wv <= 1'b0;
	if (cp_on) begin
		cp_wv <= 1'b1; cp_w <= cp_r[3:0];
		cp_r <= cp_r + 5'd1;
		if (cp_r == 5'd15) cp_on <= 1'b0;
	end

	case (state)
	S_IDLE:
		if (run && room && !hold) begin
			on <= on & ~{ stopm, stopm };
			stopm <= 32'd0;
			if (tick_left == 32'd0) begin
				bnd <= pending;
				if (pending) tick_left <= pend_len - { 31'd0, pend_len != 32'd0 };
				else if (armed) late <= late + 32'd1;
			end else begin
				bnd <= 1'b0;
				tick_left <= tick_left - 32'd1;
			end
			acc_l <= 26'sd0; acc_r <= 26'sd0;
			v <= 6'd0;
			clk_n <= 16'd0;
			state <= S_LOAD;
		end

	S_LOAD: state <= S_STATE;          // st[v], sh[v][0] read

	S_STATE: begin
		{ c_is16, c_loop, c_back, c_tv0, c_tv1, c_tg0, c_tg1, c_base, c_end, c_ls, c_ll, c_pos, c_frac, c_dhi,
		  c_dlo, c_gl, c_gr, c_dgl, c_dgr, c_tl, c_tr, c_ramp } <= st_q;
		if (bnd && !v[5]) begin
			// a channel voice at the boundary: at its targets (ft2-clone resetRampVolumes)
			c_gl <= { 3'd0, u_tl, 16'd0 }; c_gr <= { 3'd0, u_tr, 16'd0 };
			c_dgl <= 32'sd0; c_dgr <= 32'sd0; c_ramp <= 16'd0;
			if (shq[7:0] != 8'd0) begin af <= shq[7:0]; ak <= 5'd0; state <= S_AW; end
			else state <= on[v] ? S_R0 : S_NEXT;   // no flags, off: the reset waits for its next apply
		end else
			state <= on[v] ? S_R0 : S_NEXT;
	end

	// the apply: word aword(ak) is read, the word of ak - 1 (shq) taken
	S_AW: begin
		ak <= ak + 5'd1;
		if (ak != 5'd0) case (aw_prev)
		5'd15: a_fdl <= shq;
		5'd16: a_fdr <= shq;
		5'd17: begin
			// the fork has written the copy (st port, this clock), its line slots follow
			if (af[7] && on[v]) begin
				on[{ 1'b1, v[4:0] }] <= shq[15:0] != 16'd0;
				cp_on <= 1'b1; cp_r <= 5'd0;
			end
			if (af[0]) begin
				on[v] <= 1'b1;
				c_is16 <= af[1]; c_loop <= af[2] ? 2'd1 : af[3] ? 2'd2 : 2'd0;
				c_back <= 1'b0; c_frac <= 32'd0; c_tv0 <= 1'b0; c_tv1 <= 1'b0;
			end else if (af[6]) on[v] <= 1'b0;
		end
		5'd1: if (af[0]) c_base <= shq[24:0];
		5'd2: if (af[0]) c_end <= shq;
		5'd3: if (af[0]) c_ls <= shq;
		5'd4: if (af[0]) c_ll <= shq;
		5'd5: if (af[0]) c_pos <= shq;
		5'd6: if (af[4]) c_dhi <= shq[15:0];
		5'd7: if (af[4]) c_dlo <= shq;
		5'd14: if (af[5]) c_ramp <= shq[15:0];
		5'd8: if (af[5]) c_tl <= shq[16:0];
		5'd9: if (af[5]) c_tr <= shq[16:0];
		5'd10: a_g0l <= shq[16:0];
		5'd11: a_g0r <= shq[16:0];
		5'd12: a_dgl <= shq;
		default: begin   // 13: the last
			if (af[5]) begin
				if (c_ramp != 16'd0) begin
					c_gl <= { 3'd0, a_g0l, 16'd0 }; c_gr <= { 3'd0, a_g0r, 16'd0 };
					c_dgl <= a_dgl; c_dgr <= shq;
				end else begin
					c_gl <= { 3'd0, c_tl, 16'd0 }; c_gr <= { 3'd0, c_tr, 16'd0 };
					c_dgl <= 32'sd0; c_dgr <= 32'sd0;
				end
			end
			state <= S_ACLR;
		end
		endcase
	end
	S_ACLR: state <= S_AWAIT;          // the flags word cleared
	S_AWAIT: if (!cp_on && !cp_wv) state <= on[v] ? S_R0 : S_WB;

	// the render: the lower tap index, its address, the lines
	S_R0: begin
		r_i0 <= c_back ? c_ls + c_end - c_pos : c_pos;
		state <= S_R1;
	end
	S_R1: begin : r1
		reg [31:0] lo;
		reg [24:0] a;
		lo = c_back ? r_i0 - 32'd1 : r_i0;
		a = c_base + (c_is16 ? { lo[23:0], 1'b0 } : lo[24:0]);
		r_alo <= a;
		r_ahi <= a + (c_is16 ? 25'd2 : 25'd1);
		r_alast <= a + (c_is16 ? 25'd3 : 25'd1);
		state <= S_R2;
	end
	S_R2:
		if (!(r_alo[5] ? (c_tv1 && c_tg1 == r_alo[24:5]) : (c_tv0 && c_tg0 == r_alo[24:5]))) begin
			f_slot <= r_alo[5]; f_line <= r_alo[24:5]; beat <= 3'd0;
			m_cyc <= 1'b1; m_adr <= { r_alo[24:5], 3'd0 };
			state <= S_FETCH;
		end else if (!(r_alast[5] ? (c_tv1 && c_tg1 == r_alast[24:5]) : (c_tv0 && c_tg0 == r_alast[24:5]))) begin
			f_slot <= r_alast[5]; f_line <= r_alast[24:5]; beat <= 3'd0;
			m_cyc <= 1'b1; m_adr <= { r_alast[24:5], 3'd0 };
			state <= S_FETCH;
		end else
			state <= S_R3;              // lba / lbb = the taps
	S_FETCH:
		if (m_ack) begin
			beat <= beat + 3'd1;
			m_adr <= m_adr + 23'd1;
			if (beat == 3'd7) begin
				m_cyc <= 1'b0;
				if (f_slot) begin c_tv1 <= 1'b1; c_tg1 <= f_line; end
				else begin c_tv0 <= 1'b1; c_tg0 <= f_line; end
				state <= S_R2;
			end
		end
	S_R3: state <= S_R4;
	S_R4: begin : r4
		reg signed [15:0] tlo, thi, s0, s1;
		tlo = tap(lbqa, r_alo[1:0], c_is16);
		thi = tap(lbqb, r_ahi[1:0], c_is16);
		s0 = c_back ? thi : tlo;
		s1 = c_back ? tlo : thi;
		mul_a <= { s1[15], s1 } - { s0[15], s0 };
		mul_b <= { 1'b0, c_frac[31:16] };
		s0_r <= s0;
		state <= S_R5;
	end
	S_R5: begin prod <= mul_a * mul_b; state <= S_R6; end
	S_R6: begin
		smp <= { s0_r[15], s0_r[15], s0_r } + prod[33:16];
		gl18 <= c_gl[33:16]; gr18 <= c_gr[33:16];
		state <= S_R7;
	end
	S_R7: begin
		pl <= smp * gl18; pr <= smp * gr18;
		// the ramp, after the gains were taken
		if (c_ramp != 16'd0) begin
			c_ramp <= c_ramp - 16'd1;
			if (c_ramp == 16'd1) begin c_gl <= { 3'd0, c_tl, 16'd0 }; c_gr <= { 3'd0, c_tr, 16'd0 }; end
			else begin c_gl <= c_gl + { { 4{ c_dgl[31] } }, c_dgl }; c_gr <= c_gr + { { 4{ c_dgr[31] } }, c_dgr }; end
		end
		state <= S_R8;
	end
	S_R8: begin
		acc_l <= acc_l + { { 6{ pl[35] } }, pl[35:16] };
		acc_r <= acc_r + { { 6{ pr[35] } }, pr[35:16] };
		if (v[5] && c_ramp == 16'd0) begin on[v] <= 1'b0; state <= S_NEXT; end   // a fade-out voice ends with its ramp
		else state <= S_A0;
	end

	// the advance (ft2-clone updateSamplingPosition)
	S_A0: begin
		c_frac <= fsum[31:0];
		r_p <= p_next;
		state <= S_A1;
	end
	S_A1: begin
		r_lt <= r_p < c_end;
		r_ov <= r_p - c_end;
		r_lb <= c_end - c_ll;
		state <= S_A2;
	end
	S_A2:
		if (r_lt) begin c_pos <= r_p; state <= S_WB; end
		else if (c_loop == 2'd0) begin on[v] <= 1'b0; state <= S_WB; end
		else if (c_ll < 32'd2) begin c_pos <= c_ls; state <= S_WB; end
		else if (r_ov < c_ll) begin
			c_pos <= r_lb + r_ov;
			if (c_loop == 2'd2) c_back <= ~c_back;
			state <= S_WB;
		end else begin
			d_rem <= 33'd0; d_q <= 32'd0; d_n <= r_ov; d_i <= 6'd0;
			state <= S_DIV;
		end
	S_DIV: begin   // restoring: ov / ll, one bit a clock
		if (!d_try[32]) begin d_rem <= d_try; d_q <= { d_q[30:0], 1'b1 }; end
		else begin d_rem <= { d_rem[31:0], d_n[31] }; d_q <= { d_q[30:0], 1'b0 }; end
		d_n <= { d_n[30:0], 1'b0 };
		d_i <= d_i + 6'd1;
		if (d_i == 6'd32) begin
			c_pos <= r_lb + d_rem[31:0];
			if (c_loop == 2'd2) c_back <= c_back ^ ~d_q[0];
			state <= S_WB;
		end
	end
	S_WB: state <= S_NEXT;              // st[v] written

	S_NEXT:
		if (v == 6'd63) state <= S_FIN;
		else begin v <= v + 6'd1; state <= S_LOAD; end

	S_FIN: begin
		fifo[fw[3:0]] <= { sat_l, sat_r };
		fw <= fw + 5'd1;
		o_vld <= 1'b1; o_l <= sat_l; o_r <= sat_r;
		nsmp <= nsmp + 32'd1;
		if (clk_n > clk_max) clk_max <= clk_n;
		if (bnd) begin pending <= 1'b0; armed <= 1'b1; end
		state <= S_IDLE;
	end
	default: state <= S_IDLE;
	endcase

	// the controls (after the sequencer: a write at the start of a sample acts from the next one)
	if (w_commit) begin pending <= 1'b1; pend_len <= cpu_dat; end
	if (w_stop && cpu_dat[31:5] == 27'd0) stopm[cpu_dat[4:0]] <= 1'b1;
	if (w_run) begin
		run <= cpu_dat[0];
		if (!cpu_dat[0]) begin armed <= 1'b0; fr <= fw; end   // paused: the samples made are dropped
	end

	if (reset) begin
		state <= S_IDLE; run <= 1'b0; pending <= 1'b0; armed <= 1'b0; on <= 64'd0; stopm <= 32'd0;
		tick_left <= 32'd0; m_cyc <= 1'b0; fw <= 5'd0; fr <= 5'd0; cp_on <= 1'b0; cp_wv <= 1'b0;
	end
end

endmodule
