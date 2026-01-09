-- ================================================================================ --
-- NEORV32 CPU - Co-Processor: Custom (RISC-V Instructions) Functions Unit (CFU)    --
-- -------------------------------------------------------------------------------- --
-- For custom/user-defined RISC-V instructions. See the CPU's documentation for     --
-- more information. Also take a look at the "software-counterpart" of this default --
-- CFU hardware example in 'sw/example/demo_cfu'.                                   --
-- -------------------------------------------------------------------------------- --
-- The NEORV32 RISC-V Processor - https://github.com/stnolting/neorv32              --
-- Copyright (c) NEORV32 contributors.                                              --
-- Copyright (c) 2020 - 2025 Stephan Nolting. All rights reserved.                  --
-- Licensed under the BSD-3-Clause license, see LICENSE for details.                --
-- SPDX-License-Identifier: BSD-3-Clause                                            --
-- ================================================================================ --

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity neorv32_cpu_cp_cfu is
  port (
    -- global control --
    clk_i    : in  std_ulogic; -- global clock, rising edge
    rstn_i   : in  std_ulogic; -- global reset, low-active, async
    -- operation control --
    start_i  : in  std_ulogic; -- operation trigger/strobe
    active_i : in  std_ulogic; -- operation in progress, CPU is waiting for CFU
    -- operands (from/via custom instruction word) --
    rtype_i  : in  std_ulogic; -- instruction type (0 = R3-type, 1 = R4-type); from instruction word's "opcode[5]" bit
    funct3_i : in  std_ulogic_vector(2 downto 0); -- "funct3" bit-field from custom instruction word
    funct7_i : in  std_ulogic_vector(6 downto 0); -- "funct7" bit-field from custom instruction word
    rs1_i    : in  std_ulogic_vector(31 downto 0); -- rf source 1 via "rs1" bit-field from custom instruction word
    rs2_i    : in  std_ulogic_vector(31 downto 0); -- rf source 2 via "rs2" bit-field from custom instruction word
    rs3_i    : in  std_ulogic_vector(31 downto 0); -- rf source 3 via "rs3" bit-field from custom instruction word
    -- result and status --
    result_o : out std_ulogic_vector(31 downto 0); -- operation result
    valid_o  : out std_ulogic -- result valid, operation done; set one cycle before result_o is valid
  );
end neorv32_cpu_cp_cfu;

  -- **************************************************************************************************************************
  -- CFU Interface Documentation
  -- **************************************************************************************************************************

  -- ----------------------------------------------------------------------------------------
  -- Input Operands
  -- ----------------------------------------------------------------------------------------
  -- > rtype_i  (input,  1-bit): instruction R-type (r3 or r4); driven by the instruction word's OPCODE bit 5
  -- > funct3_i (input,  3-bit): 3-bit function select / immediate value; driven by instruction word's <funct3> bit-field
  -- > funct7_i (input,  7-bit): 7-bit function select / immediate value; driven by instruction word's <funct7> bit-field, r3-type only
  --
  -- > rs1_i (input, 32-bit): source register 1; selected by instruction word's <rs1> bit-field
  -- > rs2_i (input, 32-bit): source register 2; selected by instruction word's <rs2> bit-field
  -- > rs3_i (input, 32-bit): source register 3; selected by instruction word's <rs3> bit-field, r4-type only
  --
  -- [NOTE] All input operands/signals remain stable until the CFU operation has completed.
  --
  -- The general instruction type is identified by the <rtype_i> input.
  -- r3type_c (= 0): R3-type instruction (RISC-V custom-0 opcode); 'rs1', 'rs2', 'funct7' and 'funct3'
  -- r4type_c (= 1): R4-type instruction (RISC-V custom-1 opcode); 'rs1', 'rs2', 'rs3' and 'funct3'
  --
  -- The signals <rs1_i>, <rs2_i> and <rs3_i> provide the actual source operand data read from the CPU's register
  -- file. These register operands are addressed by the custom instruction word's 'rs1', 'rs2' and 'rs3' bit-fields.
  --
  -- [NOTE] The R4-type instructions provide an additional source register (rs3). When this input source is actually used,
  --        the hardware requirements of the register file will increase by +50% due to the additional read port.
  --
  -- The actual CFU operation can be defined by using the <funct3_i> and/or <funct7_i> signals (depending on the R-type).
  -- Both signals are driven by the according bit-fields of the custom instruction word. These literals can be used to
  -- select the actual function or to provide small literals for certain operations (like shift amounts, offsets, ...).

  -- ----------------------------------------------------------------------------------------
  -- Operation Control, Result and Status
  -- ----------------------------------------------------------------------------------------
  -- > start_i  (input, 1-bit): operation trigger (start processing, high for one cycle)
  -- > active_i (input, 1-bit): operation in progress while (optional signal)
  --
  -- > result_o (output, 32-bit): processing result
  -- > valid_o  (output,  1-bit): set high (for one cycle) when processing is done
  --
  -- The start of a new CFU operation is indicated by <start_i> being high for exactly one cycle. The CFU may operate while
  -- <active_i> is high and should terminate (and reset) all internal operations when it clears again. However, using
  -- <active_i> is optional. When the CFU has completed processing, the data returned via <result_o> will be written to the
  -- CPU's register file (indexed by the 'rd' bit-field).
  --
  -- The <valid_o> signal is used to signal the completion of the CFU operation. For pure-combinatorial instructions
  -- (completing within 1 clock cycle) <valid_o> can be hardwired to 1. If the CFU requires several clock cycles for
  -- completion the <valid_o> signal has to be set when <result_o> is valid. Otherwise, <valid_o> should be cleared.
  -- However, the CPU execution logic will evaluate <valid_o> only while <active_i> is high.
  --
  -- Example interface timing for a multi-cycle CFU operation:
  -- clk_i    ____/----\____/----\____/----\____/----\____
  -- start_i  ____/---------\_____________________________ trigger is high for one cycle
  -- active_i ____/-----------------------------\_________ cease processing when low
  -- valid_o  ________________________/---------\_________ set for one cycle when operation is done / result is valid
  -- result_o ........................|DDDDDDDDD|......... don't care ('.') except for valid-output phase ('D')
  --
  -- [NOTE] If the <valid_o> signal is not set within a bound time after the CFU has been triggered via <start_i>
  --        (default = 512 cycles; see "monitor_mc_tmo_c" constant in the main NEORV32 package file) the CFU operation
  --        is automatically terminated by the hardware (clearing <active_i>) and an illegal instruction exception is raised.


  -- **************************************************************************************************************************
  -- Actual CFU User Logic Example: XTEA - Extended Tiny Encryption Algorithm (replace this with your custom logic)
  -- **************************************************************************************************************************

  -- This CFU example implements the Extended Tiny Encryption Algorithm (XTEA).
  -- The CFU provides five r3-type instructions for encryption and decryption.
  -- Furthermore, four r4-type instruction are used for reading/writing the XTEA key registers.

  -- The RTL code was implemented according to an open-source software C reference:
  -- https://de.wikipedia.org/wiki/Extended_Tiny_Encryption_Algorithm

architecture neorv32_cpu_cp_cfu_rtl of neorv32_cpu_cp_cfu is

  -- CFU instruction type formats --
  constant r3type_c : std_ulogic := '0'; -- R3-type CFU instructions (custom-0 opcode)
  constant r4type_c : std_ulogic := '1'; -- R4-type CFU instructions (custom-1 opcode)


  
begin

  -- TM clause evaluation CFU
  -- funct3 = "000", rtype = r3type_c
  --
  -- rs1_i[11:0]   : x_bits    (input features, packed 0/1)
  -- rs2_i[11:0]   : pos_mask  (include x[k])
  -- rs2_i[23:12]  : neg_mask  (include ¬x[k])
  --
  -- clause_out = 1 if:
  --   for all k: NOT( pos_mask[k] & ~x_bits[k] ) AND NOT( neg_mask[k] & x_bits[k] )
  --   AND (pos_mask OR neg_mask) ≠ 0
  -- else 0

  result_select: process(rtype_i, funct3_i, rs1_i, rs2_i, rs3_i, start_i, active_i)
    variable x_bits       : std_ulogic_vector(11 downto 0);
    variable pos_mask     : std_ulogic_vector(11 downto 0);
    variable neg_mask     : std_ulogic_vector(11 downto 0);
    variable mismatch_pos : std_ulogic;
    variable mismatch_neg : std_ulogic;
    variable all_zero     : std_ulogic;
    variable clause_out   : std_ulogic;
    constant zero_vec     : std_ulogic_vector(11 downto 0) := (others => '0');
  begin
    -- default outputs
    result_o <= (others => '0');
    valid_o  <= '0';

    if (rtype_i = r3type_c) then
      case funct3_i is

        when "000" =>  -- TM clause eval

          -- extract fields
          x_bits   := rs1_i(11 downto 0);
          pos_mask := rs2_i(11 downto 0);
          neg_mask := rs2_i(23 downto 12);

          if (pos_mask and (not x_bits)) /= zero_vec then
            mismatch_pos := '1';
          else
            mismatch_pos := '0';
          end if;
          
          if (neg_mask and x_bits) /= zero_vec then
            mismatch_neg := '1';
          else
            mismatch_neg := '0';
          end if;
          
          if (pos_mask or neg_mask) = zero_vec then
            all_zero := '1';
          else
            all_zero := '0';
          end if;

          -- clause_out = 1 if no mismatch and not all_zero
          if (mismatch_pos = '0' and mismatch_neg = '0' and all_zero = '0') then
            clause_out := '1';
          else
            clause_out := '0';
          end if;

          result_o(0) <= clause_out;
          valid_o     <= '1';  -- combinational, result ready immediately

        when others =>
          -- unsupported funct3: leave defaults (result=0, valid=0 -> illegal instr)
          null;

      end case;

    else
      -- r4-type instructions not used: leave defaults (illegal instr)
      null;
    end if;
  end process result_select;

end neorv32_cpu_cp_cfu_rtl;
