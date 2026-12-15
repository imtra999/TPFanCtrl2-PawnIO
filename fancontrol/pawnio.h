// --------------------------------------------------------------
//
//  Thinkpad Fan Control
//
// --------------------------------------------------------------
//
//	This program and source code is in the public domain.
//
//	The author claims no copyright, copyleft, license or
//	whatsoever for the program itself.  You may use, reuse or
//	distribute it's binaries or source code in any desired way
//	or form, Useage of binaries or source shall be entirely and
//	without exception at your own risk.
//
// --------------------------------------------------------------

#ifndef PAWNIO_H
#define PAWNIO_H

#include "_prec.h"

// Opens the PawnIO device and loads the embedded ThinkPad embedded
// controller modules. Returns true if at least one EC interface is usable.
bool PawnIoInit();

// Closes the handles opened by PawnIoInit.
void PawnIoShutdown();

// True if the LpcThinkpadEC module (ports 0x1600-0x161F) is loaded.
bool PawnIoHasThinkpadEC();

// True if the LpcACPIEC module (ports 0x62/0x66) is loaded.
bool PawnIoHasAcpiEC();

// Byte-wide port I/O routed to the loaded module that permits the port.
// Returns 0xFF if the port is not available or the call failed.
UCHAR PawnIoReadPort(USHORT port);

// Writes a byte to the port; silently ignored if the port is not available.
void PawnIoWritePort(USHORT port, UCHAR value);

// Description of the last PawnIoInit failure (empty string on success).
const char* PawnIoGetLastError();

#endif // PAWNIO_H
