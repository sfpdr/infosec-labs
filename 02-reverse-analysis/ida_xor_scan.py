"""Поиск XOR-инструкций внутри IDA."""

import ida_ua
import idautils
import idc


def iter_instructions():
    """Перебирает инструкции всех известных функций."""
    for func_ea in idautils.Functions():
        for ea in idautils.FuncItems(func_ea):
            yield ea


def xor_analysis():
    """Выводит XOR-инструкции с различными операндами."""
    for ea in iter_instructions():
        if idc.print_insn_mnem(ea) != "xor":
            continue

        op0 = idc.print_operand(ea, 0)
        op1 = idc.print_operand(ea, 1)
        if op0 != op1:
            print(hex(ea), "xor", op0, op1)


def find_xor_strings():
    """Выводит XOR-инструкции с константой во втором операнде."""
    for ea in iter_instructions():
        if idc.print_insn_mnem(ea) != "xor":
            continue

        if idc.get_operand_type(ea, 1) == ida_ua.o_imm:
            print(hex(ea), "xor", idc.print_operand(ea, 0), idc.print_operand(ea, 1))


if __name__ == "__main__":
    xor_analysis()
    find_xor_strings()
