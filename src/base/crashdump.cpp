#include "crashdump.h"

#include "detect.h"

#if defined(CONF_FAMILY_WINDOWS)
#include "windows.h"

#include <cwchar>
#include <windows.h>

namespace
{
wchar_t s_aExceptionPath[32768];
LPTOP_LEVEL_EXCEPTION_FILTER s_pPreviousExceptionFilter = nullptr;
volatile LONG s_ExceptionWritten = 0;

LONG WINAPI WriteExceptionCode(EXCEPTION_POINTERS *pException)
{
	if(pException && pException->ExceptionRecord && InterlockedCompareExchange(&s_ExceptionWritten, 1, 0) == 0)
	{
		const HANDLE File = CreateFileW(s_aExceptionPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
		if(File != INVALID_HANDLE_VALUE)
		{
			const DWORD Code = pException->ExceptionRecord->ExceptionCode;
			const unsigned char aRecord[] = {'R', 'I', 'S', 'E', 'C', 'R', '1', '\n',
				static_cast<unsigned char>(Code >> 24), static_cast<unsigned char>(Code >> 16),
				static_cast<unsigned char>(Code >> 8), static_cast<unsigned char>(Code)};
			DWORD Written = 0;
			WriteFile(File, aRecord, sizeof(aRecord), &Written, nullptr);
			CloseHandle(File);
		}
	}
	return s_pPreviousExceptionFilter ? s_pPreviousExceptionFilter(pException) : EXCEPTION_CONTINUE_SEARCH;
}

void InitializeExceptionLog(const char *pPath)
{
	const auto WidePath = windows_utf8_to_wide(pPath);
	if(WidePath.empty() || WidePath.size() >= sizeof(s_aExceptionPath) / sizeof(s_aExceptionPath[0]))
		return;
	std::wmemcpy(s_aExceptionPath, WidePath.c_str(), WidePath.size() + 1);
	s_pPreviousExceptionFilter = SetUnhandledExceptionFilter(WriteExceptionCode);
}
}
#endif

#if defined(CONF_CRASHDUMP)
#if !defined(CONF_FAMILY_WINDOWS)
#error crash dumping not implemented
#else

#include "log.h"
#include "windows.h"

#include <windows.h>

static const char *CRASHDUMP_LIB = "exchndl.dll";
static const char *CRASHDUMP_FN = "ExcHndlSetLogFileNameW";
void crashdump_init_if_available(const char *log_file_path)
{
	HMODULE pCrashdumpLib = LoadLibraryA(CRASHDUMP_LIB);
	if(pCrashdumpLib == nullptr)
	{
		const DWORD LastError = GetLastError();
		const std::string ErrorMsg = windows_format_system_message(LastError);
		log_error("crashdump", "failed to load crashdump library '%s' (error %ld %s)", CRASHDUMP_LIB, LastError, ErrorMsg.c_str());
		InitializeExceptionLog(log_file_path);
		return;
	}
	const std::wstring wide_log_file_path = windows_utf8_to_wide(log_file_path);
	// Intentional
#ifdef __MINGW32__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
	auto exception_log_file_path_func = (BOOL(APIENTRY *)(const WCHAR *))(GetProcAddress(pCrashdumpLib, CRASHDUMP_FN));
#ifdef __MINGW32__
#pragma GCC diagnostic pop
#endif
	if(exception_log_file_path_func == nullptr)
	{
		const DWORD LastError = GetLastError();
		const std::string ErrorMsg = windows_format_system_message(LastError);
		log_error("exception_handling", "could not find function '%s' in exception handling library (error %ld %s)", CRASHDUMP_FN, LastError, ErrorMsg.c_str());
		InitializeExceptionLog(log_file_path);
		return;
	}

	if(!exception_log_file_path_func(wide_log_file_path.c_str()))
		InitializeExceptionLog(log_file_path);
}
#endif
#else
void crashdump_init_if_available(const char *log_file_path)
{
#if defined(CONF_FAMILY_WINDOWS)
	InitializeExceptionLog(log_file_path);
#else
	(void)log_file_path;
#endif
}
#endif
