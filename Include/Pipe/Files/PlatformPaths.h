// Copyright 2015-2026 Piperift. All Rights Reserved.

#pragma once

#include "Pipe/Core/StringView.h"
#include "Pipe/Export.h"
#include "PipePlatform.h"


#if P_PLATFORM_LINUX
	#include <linux/limits.h>
#endif


namespace p
{
	struct P_API GenericPlatformPaths
	{
		static constexpr u32 GetMaxPathLength()
		{
			return 128;
		}

		static StringView GetExecutableFile() = delete;
		static StringView GetExecutablePath() = delete;
		static StringView GetBasePath()       = delete;

		static StringView GetUserPath();
		static StringView GetUserTempPath();
		static StringView GetUserHomePath();
		static StringView GetUserDownloadsPath();
		static StringView GetUserSettingsPath();
		static StringView GetAppSettingsPath();

		static StringView GetCurrentPath()          = delete;
		static void SetCurrentPath(StringView path) = delete;

		/** Content saved to compiler or project directories should be rerouted to user directories
		 * instead **/
		static bool ShouldSaveToUserDir()
		{
			return false;
		}
		static void ShowFolder(StringView path);

		/** Opens a URL in the system default browser/handler. */
		static bool OpenUrl(StringView url);
		/**
		 * Registers this executable as the handler for a URI scheme (e.g. "myprogram").
		 * Uses the current executable when `executable` is empty.
		 */
		static bool RegisterLinkProtocol(StringView scheme, StringView executable = {});
	};


#if P_PLATFORM_WINDOWS
	struct P_API WindowsPlatformPaths : public GenericPlatformPaths
	{
		static u32 GetMaxPathLength();

		static StringView GetExecutableFile();
		static StringView GetExecutablePath();
		static StringView GetBasePath();

		static StringView GetUserPath();
		static StringView GetUserTempPath();
		static StringView GetUserDownloadsPath();
		static StringView GetUserSettingsPath();
		static StringView GetAppSettingsPath();

		static StringView GetCurrentPath();
		static bool SetCurrentPath(StringView path);

		static void ShowFolder(StringView path);

		static bool OpenUrl(StringView url);
		static bool RegisterLinkProtocol(StringView scheme, StringView executable = {});
	};
	using PlatformPaths = WindowsPlatformPaths;

#elif P_PLATFORM_LINUX
	struct P_API LinuxPlatformPaths : public GenericPlatformPaths
	{
		static constexpr u32 GetMaxPathLength()
		{
			return PATH_MAX;
		}

		static StringView GetExecutableFile();
		static StringView GetExecutablePath();
		static StringView GetBasePath();

		static StringView GetUserPath();
		static StringView GetUserTempPath();
		static StringView GetUserHomePath();
		static StringView GetUserDownloadsPath();
		static StringView GetUserSettingsPath();
		static StringView GetAppSettingsPath();

		static StringView GetCurrentPath();
		static bool SetCurrentPath(StringView path);

		static void ShowFolder(StringView path);

		static bool OpenUrl(StringView url);
		static bool RegisterLinkProtocol(StringView scheme, StringView executable = {});
	};
	using PlatformPaths = LinuxPlatformPaths;

#elif P_PLATFORM_MACOS
	struct P_API MacPlatformPaths : public GenericPlatformPaths
	{
		static constexpr u32 GetMaxPathLength()
		{
			return 1024;
		}

		static StringView GetExecutableFile();
		static StringView GetExecutablePath();
		static StringView GetBasePath();

		static StringView GetUserPath();
		static StringView GetUserTempPath();
		static StringView GetUserHomePath();
		static StringView GetUserDownloadsPath();
		static StringView GetUserSettingsPath();
		static StringView GetAppSettingsPath();

		static StringView GetCurrentPath();
		static bool SetCurrentPath(StringView path);

		static void ShowFolder(StringView path);

		static bool OpenUrl(StringView url);
		static bool RegisterLinkProtocol(StringView scheme, StringView executable = {});
	};
	using PlatformPaths = MacPlatformPaths;
#else
	#error Unknown platform
#endif
}    // namespace p
