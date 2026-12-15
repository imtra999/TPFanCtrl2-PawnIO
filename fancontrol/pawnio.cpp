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

#include "_prec.h"
#include <winioctl.h>
#include "pawnio.h"

namespace {

// Values from PawnIO's pawnio_um.h (device type and IOCTL codes).
const DWORD PAWNIO_DEVICE_TYPE = 41394;
const DWORD IOCTL_PIO_LOAD_BINARY = CTL_CODE(PAWNIO_DEVICE_TYPE, 0x821, METHOD_BUFFERED, FILE_ANY_ACCESS);
const DWORD IOCTL_PIO_EXECUTE_FN = CTL_CODE(PAWNIO_DEVICE_TYPE, 0x841, METHOD_BUFFERED, FILE_ANY_ACCESS);

// Resource IDs of the embedded signed PawnIO.Modules blobs (see res/fancontrol.rc).
const int RESOURCE_LPCTHINKPADEC = 100;
const int RESOURCE_LPCACPIEC = 101;

const USHORT THINKPAD_EC_FIRST_PORT = 0x1600;
const USHORT THINKPAD_EC_LAST_PORT = 0x161F;
const USHORT ACPI_EC_DATA_PORT = 0x62;
const USHORT ACPI_EC_CTRL_PORT = 0x66;

// IOCTL_PIO_EXECUTE_FN expects a 32 byte zero-padded function name
// followed by 64-bit input cells.
const size_t PAWNIO_FN_NAME_LENGTH = 32;
const size_t PAWNIO_MAX_INPUT_CELLS = 2;

HANDLE g_thinkpadHandle = INVALID_HANDLE_VALUE;
HANDLE g_acpiHandle = INVALID_HANDLE_VALUE;
char g_lastError[256] = "";

HANDLE OpenDevice() {
	return ::CreateFileW(L"\\\\.\\PawnIO",
		GENERIC_READ | GENERIC_WRITE,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		NULL,
		OPEN_EXISTING,
		0,
		NULL);
}

bool LoadModuleFromResource(HANDLE handle, int resourceId, DWORD* errorCode) {
	HMODULE module = ::GetModuleHandleW(NULL);
	// RT_RCDATA is MAKEINTRESOURCE(10); use the wide API explicitly
	// so the lookup does not depend on the UNICODE define.
	HRSRC resource = ::FindResourceW(module, MAKEINTRESOURCEW(resourceId), MAKEINTRESOURCEW(10));
	if (resource == NULL) {
		if (errorCode) *errorCode = ::GetLastError();
		return false;
	}

	DWORD size = ::SizeofResource(module, resource);
	HGLOBAL loaded = ::LoadResource(module, resource);
	const void* blob = (loaded != NULL) ? ::LockResource(loaded) : NULL;
	if (blob == NULL || size == 0) {
		if (errorCode) {
			DWORD err = ::GetLastError();
			*errorCode = (err != 0) ? err : ERROR_RESOURCE_DATA_NOT_FOUND;
		}
		return false;
	}

	DWORD bytesReturned = 0;
	if (!::DeviceIoControl(handle, IOCTL_PIO_LOAD_BINARY,
			const_cast<void*>(blob), size,
			NULL, 0, &bytesReturned, NULL)) {
		if (errorCode) *errorCode = ::GetLastError();
		return false;
	}
	return true;
}

HANDLE OpenAndLoadModule(int resourceId, DWORD* errorCode) {
	HANDLE handle = OpenDevice();
	if (handle == INVALID_HANDLE_VALUE) {
		if (errorCode) *errorCode = ::GetLastError();
		return INVALID_HANDLE_VALUE;
	}

	if (!LoadModuleFromResource(handle, resourceId, errorCode)) {
		::CloseHandle(handle);
		return INVALID_HANDLE_VALUE;
	}
	return handle;
}

bool ExecuteFunction(HANDLE handle, const char* functionName,
		const UINT64* inputCells, size_t inputCount,
		UINT64* outputCells, size_t outputCount) {
	if (inputCount > PAWNIO_MAX_INPUT_CELLS) return false;

	BYTE inputBuffer[PAWNIO_FN_NAME_LENGTH + PAWNIO_MAX_INPUT_CELLS * sizeof(UINT64)];
	::ZeroMemory(inputBuffer, sizeof(inputBuffer));
	::lstrcpynA(reinterpret_cast<LPSTR>(inputBuffer), functionName, PAWNIO_FN_NAME_LENGTH);
	for (size_t i = 0; i < inputCount; ++i) {
		memcpy(inputBuffer + PAWNIO_FN_NAME_LENGTH + i * sizeof(UINT64),
			&inputCells[i], sizeof(UINT64));
	}

	DWORD inputSize = static_cast<DWORD>(PAWNIO_FN_NAME_LENGTH + inputCount * sizeof(UINT64));
	DWORD outputSize = static_cast<DWORD>(outputCount * sizeof(UINT64));
	DWORD bytesReturned = 0;
	return ::DeviceIoControl(handle, IOCTL_PIO_EXECUTE_FN,
		inputBuffer, inputSize,
		outputCells, outputSize,
		&bytesReturned, NULL) != FALSE;
}

bool ReadPortFromModule(HANDLE handle, USHORT port, UCHAR* value) {
	UINT64 input[1] = { port };
	UINT64 output[1] = { 0xFF };
	if (!ExecuteFunction(handle, "ioctl_pio_read", input, 1, output, 1))
		return false;
	*value = static_cast<UCHAR>(output[0] & 0xFF);
	return true;
}

bool WritePortToModule(HANDLE handle, USHORT port, UCHAR value) {
	UINT64 input[2] = { port, value };
	return ExecuteFunction(handle, "ioctl_pio_write", input, 2, NULL, 0);
}

bool IsThinkpadPort(USHORT port) {
	return port >= THINKPAD_EC_FIRST_PORT && port <= THINKPAD_EC_LAST_PORT;
}

bool IsAcpiPort(USHORT port) {
	return port == ACPI_EC_DATA_PORT || port == ACPI_EC_CTRL_PORT;
}

} // namespace

const char* PawnIoGetLastError() {
	return g_lastError;
}

bool PawnIoHasThinkpadEC() {
	return g_thinkpadHandle != INVALID_HANDLE_VALUE;
}

bool PawnIoHasAcpiEC() {
	return g_acpiHandle != INVALID_HANDLE_VALUE;
}

bool PawnIoInit() {
	PawnIoShutdown();
	g_lastError[0] = '\0';

	HANDLE probe = OpenDevice();
	if (probe == INVALID_HANDLE_VALUE) {
		DWORD err = ::GetLastError();
		sprintf_s(g_lastError, sizeof(g_lastError),
			"Could not open PawnIO device (error %lu).\r\n"
			"Install PawnIO from https://pawnio.eu/ and run as administrator.",
			err);
		return false;
	}
	::CloseHandle(probe);

	DWORD thinkpadError = 0;
	DWORD acpiError = 0;
	g_thinkpadHandle = OpenAndLoadModule(RESOURCE_LPCTHINKPADEC, &thinkpadError);
	g_acpiHandle = OpenAndLoadModule(RESOURCE_LPCACPIEC, &acpiError);

	if (g_thinkpadHandle == INVALID_HANDLE_VALUE && g_acpiHandle == INVALID_HANDLE_VALUE) {
		sprintf_s(g_lastError, sizeof(g_lastError),
			"Could not load PawnIO EC modules (LpcThinkpadEC: error %lu, LpcACPIEC: error %lu).",
			thinkpadError, acpiError);
		return false;
	}
	return true;
}

void PawnIoShutdown() {
	if (g_thinkpadHandle != INVALID_HANDLE_VALUE) {
		::CloseHandle(g_thinkpadHandle);
		g_thinkpadHandle = INVALID_HANDLE_VALUE;
	}
	if (g_acpiHandle != INVALID_HANDLE_VALUE) {
		::CloseHandle(g_acpiHandle);
		g_acpiHandle = INVALID_HANDLE_VALUE;
	}
}

UCHAR PawnIoReadPort(USHORT port) {
	UCHAR value = 0xFF;
	if (IsThinkpadPort(port)) {
		if (g_thinkpadHandle != INVALID_HANDLE_VALUE &&
				ReadPortFromModule(g_thinkpadHandle, port, &value))
			return value;
	}
	else if (IsAcpiPort(port)) {
		if (g_acpiHandle != INVALID_HANDLE_VALUE &&
				ReadPortFromModule(g_acpiHandle, port, &value))
			return value;
	}
	return 0xFF;
}

void PawnIoWritePort(USHORT port, UCHAR value) {
	if (IsThinkpadPort(port)) {
		if (g_thinkpadHandle != INVALID_HANDLE_VALUE)
			WritePortToModule(g_thinkpadHandle, port, value);
	}
	else if (IsAcpiPort(port)) {
		if (g_acpiHandle != INVALID_HANDLE_VALUE)
			WritePortToModule(g_acpiHandle, port, value);
	}
}
