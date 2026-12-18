#!/usr/bin/env python3
"""Generate the kCFI fix for the PVR/SGX DDK 1.17 bridge dispatch table.

The DDK registers each ioctl handler ("bridge wrapper") with
SetDispatchTableEntry(), which casts the handler to the generic
BridgeWrapperFunction type. Most handlers take typed IN/OUT structs instead
of void pointers, so every ioctl makes an indirect call through a mismatched
function type. With CONFIG_CFI (clang kCFI) that traps in BridgedDispatchKM.

This script gives every handler a thunk with the exact generic signature,
which calls the real handler directly. C converts void * implicitly, so no
function pointer is ever cast. The thunk is emitted right after the handler's
body, so it inherits the handler's #if guards. SetDispatchTableEntry() then
stores the thunk without a cast, and the compiler checks the type.

Usage: gen-pvrsgx-cfi-patch.py <tree-with-0100-applied> <output.patch>
"""
import difflib
import re
import sys
from pathlib import Path

DDK = "drivers/gpu/drm/pvrsgx/1.17.4948957/eurasia_km/services4/srvkm/bridged"
HEADER = f"{DDK}/bridged_pvr_bridge.h"
SOURCES = [f"{DDK}/bridged_pvr_bridge.c", f"{DDK}/sgx/bridged_sgx_bridge.c"]
# Handlers that already have the exact BridgeWrapperFunction signature.
GENERIC = {"DummyBW"}

OLD_MACRO = (
    "#define SetDispatchTableEntry(ui32Index, pfFunction) \\\n"
    "\t_SetDispatchTableEntry(PVRSRV_GET_BRIDGE_ID(ui32Index), #ui32Index, "
    "(BridgeWrapperFunction)pfFunction, #pfFunction)\n"
)
NEW_MACRO = (
    "/*\n"
    " * kCFI: never cast a handler to BridgeWrapperFunction. Each handler gets a\n"
    " * thunk with the exact generic signature (PVR_BRIDGE_THUNK, placed after\n"
    " * the handler), and the table stores the thunk.\n"
    " */\n"
    "#define PVR_BRIDGE_THUNK(pfFunction) \\\n"
    "static IMG_INT pfFunction##_Thunk(IMG_UINT32 ui32BridgeID, \\\n"
    "\t\t\t\t  IMG_VOID *psBridgeIn, \\\n"
    "\t\t\t\t  IMG_VOID *psBridgeOut, \\\n"
    "\t\t\t\t  PVRSRV_PER_PROCESS_DATA *psPerProc) \\\n"
    "{ \\\n"
    "\treturn pfFunction(ui32BridgeID, psBridgeIn, psBridgeOut, psPerProc); \\\n"
    "}\n"
    "#define DummyBW_Thunk DummyBW\n"
    "\n"
    "#define SetDispatchTableEntry(ui32Index, pfFunction) \\\n"
    "\t_SetDispatchTableEntry(PVRSRV_GET_BRIDGE_ID(ui32Index), #ui32Index, "
    "pfFunction##_Thunk, #pfFunction)\n"
)

REGISTER = re.compile(r"SetDispatchTableEntry\(\s*[A-Z0-9_]+\s*,\s*&?\s*([A-Za-z0-9_]+)\s*\)")


def add_thunks(text: str, path: str) -> str:
    names = sorted(set(REGISTER.findall(text)) - GENERIC)
    lines = text.split("\n")
    inserts = {}  # line index after which to insert -> thunk name
    for name in names:
        found = 0
        for i, line in enumerate(lines):
            if not re.match(rf"^{name}\s*\(", line):
                continue
            # A definition: the next column-0 line that is "{" or ";" decides.
            j = i
            while j < len(lines) and lines[j] not in ("{",) and not lines[j].rstrip().endswith(";"):
                j += 1
            if j >= len(lines) or lines[j] != "{":
                continue  # a prototype
            k = j + 1
            while k < len(lines) and not re.match(r"^}\s*$", lines[k]):
                k += 1
            if k >= len(lines):
                sys.exit(f"{path}: no end of body for {name}")
            inserts[k] = name
            found += 1
        if not found:
            sys.exit(f"{path}: no definition found for {name}")
    out = []
    for i, line in enumerate(lines):
        out.append(line)
        if i in inserts:
            out.append(f"PVR_BRIDGE_THUNK({inserts[i]})")
    print(f"{path}: {len(names)} handlers, {len(inserts)} thunks", file=sys.stderr)
    return "\n".join(out)


def main() -> None:
    tree, output = Path(sys.argv[1]), Path(sys.argv[2])
    patch = []
    for rel in [HEADER, *SOURCES]:
        old = (tree / rel).read_text()
        if rel == HEADER:
            if old.count(OLD_MACRO) != 1:
                sys.exit("SetDispatchTableEntry macro not found exactly once")
            new = old.replace(OLD_MACRO, NEW_MACRO)
        else:
            new = add_thunks(old, rel)
        patch += difflib.unified_diff(
            old.splitlines(keepends=True), new.splitlines(keepends=True),
            f"a/{rel}", f"b/{rel}", n=3)
    output.write_text(
        "From: juampiludu <juanzakka@gmail.com>\n"
        "Subject: [PATCH] drm: pvrsgx: 1.17: call bridge handlers through typed thunks\n"
        "\n"
        "SetDispatchTableEntry() casts every bridge handler to\n"
        "BridgeWrapperFunction, although most handlers take typed IN/OUT\n"
        "structs. The indirect call in BridgedDispatchKM() then has a type\n"
        "mismatch, and with CONFIG_CFI (clang kCFI) it traps on the first ioctl:\n"
        "\n"
        "  Internal error: Oops - undefined instruction: 0 [#1] SMP ARM\n"
        "  PC is at BridgedDispatchKM+0x22c/0x274 [pvrsrvkm_omap4_sgx540_120]\n"
        "\n"
        "Give each handler a thunk with the exact generic signature that calls\n"
        "it directly, and store the thunks without casts.\n"
        "\n"
        "Generated by image/gen-pvrsgx-cfi-patch.py.\n"
        "---\n" + "".join(patch))


if __name__ == "__main__":
    main()
