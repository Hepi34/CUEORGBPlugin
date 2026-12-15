#pragma once

// Small diagnostic log for the plugin. iCUE's own logs only show what iCUE receives, not why,
// so this file records which OpenRGB devices/zones were found and how devices.json was applied.
//
// Location: %ProgramData%\CUEORGBPlugin\CUEORGBPlugin.log  (usually C:\ProgramData\CUEORGBPlugin)
//
// Size is bounded: at most two files exist. On every start the last log is kept as
// CUEORGBPlugin.previous.log (so a crash log survives iCUE restarting the plugin), and each
// file stops growing at kMaxLogSize.

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace PluginLog
{
	constexpr long kMaxLogSize = 1024 * 1024; // 1 MB per file

	inline std::mutex& Mutex()
	{
		static std::mutex m;
		return m;
	}

	inline FILE*& File()
	{
		static FILE* f = nullptr;
		return f;
	}

	inline bool& Truncated()
	{
		static bool truncated = false;
		return truncated;
	}

	inline std::wstring Directory()
	{
		wchar_t buffer[MAX_PATH] = { 0 };
		if (!GetEnvironmentVariableW(L"ProgramData", buffer, MAX_PATH))
		{
			return L"C:\\ProgramData\\CUEORGBPlugin";
		}
		return std::wstring(buffer) + L"\\CUEORGBPlugin";
	}

	// Starts a fresh log for this session, keeping the previous one
	inline void Open()
	{
		std::lock_guard<std::mutex> lock(Mutex());
		if (File())
		{
			return;
		}

		const std::wstring dir = Directory();
		CreateDirectoryW(dir.c_str(), nullptr);

		const std::wstring current = dir + L"\\CUEORGBPlugin.log";
		const std::wstring previous = dir + L"\\CUEORGBPlugin.previous.log";
		MoveFileExW(current.c_str(), previous.c_str(), MOVEFILE_REPLACE_EXISTING);

		FILE* f = nullptr;
		if (_wfopen_s(&f, current.c_str(), L"w") == 0)
		{
			File() = f;
			Truncated() = false;
		}
	}

	inline void Close()
	{
		std::lock_guard<std::mutex> lock(Mutex());
		if (File())
		{
			fclose(File());
			File() = nullptr;
		}
	}

	inline void Write(const char* format, ...)
	{
		char message[2048];
		va_list args;
		va_start(args, format);
		vsnprintf(message, sizeof(message), format, args);
		va_end(args);

		SYSTEMTIME t;
		GetLocalTime(&t);

		std::lock_guard<std::mutex> lock(Mutex());
		if (!File() || Truncated())
		{
			return;
		}

		if (ftell(File()) > kMaxLogSize)
		{
			fprintf(File(), "--- log size limit reached, further messages are dropped ---\n");
			fflush(File());
			Truncated() = true;
			return;
		}

		fprintf(File(), "%02d:%02d:%02d.%03d  %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, message);
		fflush(File());
	}
}
