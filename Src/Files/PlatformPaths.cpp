// Copyright 2015-2026 Piperift. All Rights Reserved.

#include "Pipe/Files/PlatformPaths.h"

#include "Pipe/Core/FixedString.h"
#include "Pipe/Core/Log.h"
#include "Pipe/Core/Subprocess.h"
#include "Pipe/Files/Files.h"
#include "Pipe/Files/Paths.h"
#include "PipeStrings.h"


#if P_PLATFORM_WINDOWS
	#pragma comment(lib, "advapi32.lib")
	#include <combaseapi.h>
	#include <shlobj.h> /* SHGetKnownFolderPath(), FOLDERID_... */
	#include <Windows.h>
#elif P_PLATFORM_LINUX
	#include <pwd.h>
	#include <unistd.h>
#elif P_PLATFORM_MACOS
	#include <fcntl.h>
	#include <libproc.h>
	#include <mach-o/dyld.h>
	#include <mach/thread_act.h>
	#include <mach/thread_policy.h>
	#include <pwd.h>
	#include <unistd.h>
#endif


namespace p
{
#if !P_PLATFORM_WINDOWS
	namespace
	{
		String RunProcessOutput(TView<const char* const> command)
		{
			auto process = RunProcess(
			    command, SubprocessOptions::CombinedOutErr | SubprocessOptions::SearchUserPath);
			if (!process.IsSet())
			{
				return {};
			}
			String output;
			char buffer[256];
			while (const u32 read = ReadProcessCout(&process.Get(), buffer, sizeof(buffer)))
			{
				output.append(buffer, read);
			}
			WaitProcess(&process.Get(), nullptr);
			while (!output.empty() && (output.back() == '\n' || output.back() == '\r'))
			{
				output.pop_back();
			}
			return output;
		}

		bool SpawnDetached(TView<const char* const> command, bool wait = false)
		{
			auto process = RunProcess(
			    command, SubprocessOptions::CombinedOutErr | SubprocessOptions::SearchUserPath);
			if (!process.IsSet())
			{
				return false;
			}
			if (wait)
			{
				WaitProcess(&process.Get(), nullptr);
			}
			return true;
		}
	}    // namespace
#endif

	StringView GenericPlatformPaths::GetUserPath()
	{
		// default to the base directory
		return PlatformPaths::GetBasePath();
	}

	StringView GenericPlatformPaths::GetUserDownloadsPath()
	{
		return GetUserPath();
	}

	StringView GenericPlatformPaths::GetUserTempPath()
	{
		// default to the base directory
		return PlatformPaths::GetBasePath();
	}

	StringView GenericPlatformPaths::GetUserSettingsPath()
	{
		// default to the base directory
		return PlatformPaths::GetBasePath();
	}

	StringView GenericPlatformPaths::GetAppSettingsPath()
	{
		// default to the base directory
		return PlatformPaths::GetBasePath();
	}

	void GenericPlatformPaths::ShowFolder(StringView path)
	{
		Error("ShowFolder not implemented on this platform");
	}

	bool GenericPlatformPaths::OpenUrl(StringView url)
	{
		Error("OpenUrl not available on this platform");
		return false;
	}

	bool GenericPlatformPaths::RegisterLinkProtocol(StringView scheme, StringView executable)
	{
		Error("RegisterLinkProtocol not available on this platform");
		return false;
	}


#if P_PLATFORM_WINDOWS

	bool AreLongPathsEnabled()
	{
		if (HMODULE Handle = GetModuleHandle(TEXT("ntdll.dll")))
		{
			using EnabledFunction = BOOLEAN(NTAPI*)();
			auto RtlAreLongPathsEnabled =
			    (EnabledFunction)(void*)GetProcAddress(Handle, "RtlAreLongPathsEnabled");

			return RtlAreLongPathsEnabled != nullptr && RtlAreLongPathsEnabled();
		}
		return false;
	}

	template<typename StringType, typename TStringGetterFunc>
	static void GetStringFromWindowsAPI(
	    StringType& result, TStringGetterFunc stringGetter, u32 initialSize = 128)
	{
		if (initialSize <= 0)
		{
			initialSize = 128;    // MAX_PATH. Not worth including Windows.h
		}

		for (u32 length = initialSize;;)
		{
			result.resize(length);
			length = stringGetter(result.data(), result.size());
			if (length == 0)
			{
				result.clear();
				break;
			}
			else if (length <= u32(result.size()))
			{
				result.resize(length);
				result.shrink_to_fit();
				break;
			}
		}
	}

	u32 WindowsPlatformPaths::GetMaxPathLength()
	{
		static const u32 maxPath = AreLongPathsEnabled() ? 32767 : MAX_PATH;
		return maxPath;
	}

	StringView WindowsPlatformPaths::GetExecutableFile()
	{
		static String executablePath;
		if (executablePath.empty())
		{
			GetStringFromWindowsAPI(executablePath, [](char* buffer, sizet size)
			{
				return GetModuleFileNameA(nullptr, buffer, u32(size));
			});
		}
		return executablePath;
	}

	StringView WindowsPlatformPaths::GetExecutablePath()
	{
		return GetParentPath(GetExecutableFile());
	}

	StringView WindowsPlatformPaths::GetBasePath()
	{
		return GetExecutablePath();
	}

	StringView WindowsPlatformPaths::GetUserPath()
	{
		static String userPath;
		if (userPath.empty())
		{
			// get the local AppData directory
			WideChar* path = nullptr;
			HRESULT Ret    = SHGetKnownFolderPath(FOLDERID_Documents, 0, NULL, &path);
			if (SUCCEEDED(Ret))
			{
				// make the base user dir path
				userPath = Strings::Convert<String>(TStringView<WideChar>{path});
				std::replace(userPath.begin(), userPath.end(), '\\', '/');
				userPath.push_back('/');
				CoTaskMemFree(path);
			}
		}
		return userPath;
	}

	StringView WindowsPlatformPaths::GetUserDownloadsPath()
	{
		static String downloadsPath;
		if (downloadsPath.empty())
		{
			WideChar* path = nullptr;
			HRESULT Ret    = SHGetKnownFolderPath(FOLDERID_Downloads, 0, NULL, &path);
			if (SUCCEEDED(Ret))
			{
				downloadsPath = Strings::Convert<String>(TStringView<WideChar>{path});
				std::replace(downloadsPath.begin(), downloadsPath.end(), '\\', '/');
				downloadsPath.push_back('/');
				CoTaskMemFree(path);
			}
		}
		return downloadsPath;
	}

	StringView WindowsPlatformPaths::GetUserTempPath()
	{
		static String userTempPath;
		if (userTempPath.empty())
		{
			char tempPath[MAX_PATH];
			ZeroMemory(tempPath, sizeof(char) * MAX_PATH);

			::GetTempPathA(MAX_PATH, tempPath);

			// Always expand the temp path in case windows returns short directory names.
			char fullTempPath[MAX_PATH];
			ZeroMemory(fullTempPath, sizeof(char) * MAX_PATH);
			::GetLongPathNameA(tempPath, fullTempPath, MAX_PATH);

			userTempPath = Strings::Convert<String>(TStringView<char>{fullTempPath});
			std::replace(userTempPath.begin(), userTempPath.end(), '\\', '/');
		}
		return userTempPath;
	}

	StringView WindowsPlatformPaths::GetUserSettingsPath()
	{
		static String userSettingsPath;
		if (userSettingsPath.empty())
		{
			// get the local AppData directory
			WideChar* path = nullptr;
			HRESULT Ret    = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, NULL, &path);
			if (SUCCEEDED(Ret))
			{
				// make the base user dir path
				userSettingsPath = Strings::Convert<String>(TStringView<WideChar>{path});
				std::replace(userSettingsPath.begin(), userSettingsPath.end(), '\\', '/');
				userSettingsPath.push_back('/');
				CoTaskMemFree(path);
			}
		}
		return userSettingsPath;
	}

	StringView WindowsPlatformPaths::GetAppSettingsPath()
	{
		static String appSettingsPath;
		if (!appSettingsPath.size())
		{
			// get the local AppData directory
			WideChar* path = nullptr;
			HRESULT Ret    = SHGetKnownFolderPath(FOLDERID_ProgramData, 0, NULL, &path);
			if (SUCCEEDED(Ret))
			{
				// make the base user dir path
				appSettingsPath = Strings::Convert<String>(TStringView<WideChar>{path});
				std::replace(appSettingsPath.begin(), appSettingsPath.end(), '\\', '/');
				CoTaskMemFree(path);
			}
		}
		return appSettingsPath;
	}

	StringView WindowsPlatformPaths::GetCurrentPath()
	{
		static String path;
		GetStringFromWindowsAPI(path, [](char* buffer, sizet size)
		{
			return ::GetCurrentDirectoryA(size, buffer);
		});
		return path;
	}

	bool WindowsPlatformPaths::SetCurrentPath(StringView path)
	{
		return ::SetCurrentDirectoryA(path.data());
	}


	void WindowsPlatformPaths::ShowFolder(StringView path)
	{
		if (!Exists(path))
		{
			return;
		}

		if (IsFolder(path))
		{
			const String parameters{path};    // Make sure path is /0 terminated
			::ShellExecuteA(nullptr, "explore", parameters.data(), nullptr, nullptr, SW_SHOWNORMAL);
		}
		else if (IsFile(path))
		{
			const String parameters = Format("/select,{}", path);
			::ShellExecuteA(
			    nullptr, "open", "explorer.exe", parameters.data(), nullptr, SW_SHOWNORMAL);
		}
	}

	bool WindowsPlatformPaths::OpenUrl(StringView url)
	{
		if (url.empty())
		{
			return false;
		}
		const String target{url};
		return reinterpret_cast<intptr_t>(::ShellExecuteA(
		           nullptr, "open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL))
		     > 32;
	}

	bool WindowsPlatformPaths::RegisterLinkProtocol(StringView scheme, StringView executable)
	{
		if (scheme.empty())
		{
			return false;
		}
		const String exe = executable.empty() ? String{GetExecutableFile()} : String{executable};
		if (exe.empty())
		{
			return false;
		}
		const String base    = Format("Software\\Classes\\{}", scheme);
		const String command = Format("\"{}\" \"%1\"", exe);
		HKEY key             = nullptr;
		if (::RegCreateKeyExA(
		        HKEY_CURRENT_USER, base.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr)
		    != ERROR_SUCCESS)
		{
			return false;
		}
		const String description = Format("URL:{} protocol", scheme);
		::RegSetValueExA(key, nullptr, 0, REG_SZ,
		    reinterpret_cast<const BYTE*>(description.c_str()),
		    static_cast<DWORD>(description.size() + 1));
		::RegSetValueExA(key, "URL Protocol", 0, REG_SZ, reinterpret_cast<const BYTE*>(""), 1);
		HKEY commandKey          = nullptr;
		const String commandPath = Format("{}\\shell\\open\\command", base);
		if (::RegCreateKeyExA(HKEY_CURRENT_USER, commandPath.c_str(), 0, nullptr, 0, KEY_WRITE,
		        nullptr, &commandKey, nullptr)
		    == ERROR_SUCCESS)
		{
			::RegSetValueExA(commandKey, nullptr, 0, REG_SZ,
			    reinterpret_cast<const BYTE*>(command.c_str()),
			    static_cast<DWORD>(command.size() + 1));
			::RegCloseKey(commandKey);
		}
		::RegCloseKey(key);
		return commandKey != nullptr;
	}

#elif P_PLATFORM_LINUX

	StringView LinuxPlatformPaths::GetExecutableFile()
	{
		static String path;
		if (path.empty())
		{
			TFixedString<GetMaxPathLength(), char> rawPath{};
			if (readlink("/proc/self/exe", rawPath.data(), rawPath.size() - 1) == -1)
			{
				// readlink() failed. Unreachable
				return {};
			}

			path = Strings::Convert<String>(
			    TStringView<char>{rawPath.data(), Strings::Length(rawPath.data())});
		}
		return path;
	}
	StringView LinuxPlatformPaths::GetExecutablePath()
	{
		return GetParentPath(GetExecutableFile());
	}

	StringView LinuxPlatformPaths::GetBasePath()
	{
		return GetExecutablePath();
	}

	StringView LinuxPlatformPaths::GetUserPath()
	{
		static String userPath;
		if (userPath.empty())
		{
			userPath = RunProcessOutput({"xdg-user-dir", "DOCUMENTS"});
			if (!userPath.empty())
			{
				userPath.push_back('/');
			}

			// if xdg-user-dir did not work, use $HOME
			if (userPath.empty())
			{
				userPath = PlatformPaths::GetUserHomePath();
				AppendToPath(userPath, "Documents");
			}
		}
		return userPath;
	}

	StringView LinuxPlatformPaths::GetUserTempPath()
	{
		// Use $TMPDIR if its set otherwise fallback to /var/tmp as Windows defaults to %TEMP% which
		// does not get cleared on reboot.
		static String userTempPath;
		if (userTempPath.empty())
		{
			const char* dirValue = secure_getenv("TMPDIR");
			if (dirValue)
			{
				userTempPath = Strings::Convert<String>(TStringView<char>{dirValue});
			}
			else
			{
				userTempPath = "/var/tmp";
			}
		}
		return userTempPath;
	}

	StringView LinuxPlatformPaths::GetUserHomePath()
	{
		static String userHomePath;
		if (userHomePath.empty())
		{
			// Try user $HOME var first
			const char* dirValue = secure_getenv("HOME");
			if (dirValue && dirValue[0] != '\0')
			{
				userHomePath = Strings::Convert<String>(TStringView<char>{dirValue});
			}
			else
			{
				struct passwd* userInfo = getpwuid(geteuid());
				if (userInfo && userInfo->pw_dir && userInfo->pw_dir[0] != '\0')
				{
					userHomePath = Strings::Convert<String>(TStringView<char>{userInfo->pw_dir});
				}
				else
				{
					userHomePath = GetUserTempPath();
					p::Warning(
					    "Could get determine user home directory. Using temporary directory: {}",
					    userHomePath);
				}
			}
		}
		return userHomePath;
	}

	StringView LinuxPlatformPaths::GetUserDownloadsPath()
	{
		static String downloadsPath;
		if (downloadsPath.empty())
		{
			downloadsPath = RunProcessOutput({"xdg-user-dir", "DOWNLOAD"});
			if (downloadsPath.empty())
			{
				downloadsPath = GetUserHomePath();
				AppendToPath(downloadsPath, "Downloads");
			}
		}
		return downloadsPath;
	}

	StringView LinuxPlatformPaths::GetUserSettingsPath()
	{
		// Like on Mac we use the same folder for UserSettingsPath and AppSettingsPath
		// $HOME/.config/
		return GetAppSettingsPath();
	}

	StringView LinuxPlatformPaths::GetAppSettingsPath()
	{
		// Where pipe stores settings and configuration data.
		// On linux this is $HOME/.config/
		static String appSettingsPath;
		if (appSettingsPath.empty())
		{
			appSettingsPath = PlatformPaths::GetUserHomePath();
			AppendToPath(appSettingsPath, ".config/");
		}
		return appSettingsPath;
	}

	void LinuxPlatformPaths::ShowFolder(StringView path)
	{
		if (!Exists(path))
		{
			return;
		}

		if (!IsFolder(path))
		{
			path = GetParentPath(path);
		}
		const String fullPath{path};

		// launch file manager
		SpawnDetached({"xdg-open", fullPath.c_str()});
	}

	bool LinuxPlatformPaths::OpenUrl(StringView url)
	{
		if (url.empty())
		{
			return false;
		}
		const String target{url};
		return SpawnDetached({"xdg-open", target.c_str()});
	}

	bool LinuxPlatformPaths::RegisterLinkProtocol(StringView scheme, StringView executable)
	{
		if (scheme.empty())
		{
			return false;
		}
		const String exe = executable.empty() ? String{GetExecutableFile()} : String{executable};
		if (exe.empty())
		{
			return false;
		}
		const String appsDir = JoinPaths(GetUserHomePath(), ".local/share/applications");
		CreateFolder(appsDir, true);
		const String fileName    = Format("{}-handler.desktop", scheme);
		const String desktopPath = JoinPaths(appsDir, fileName);
		const String content     = Format(
		    "[Desktop Entry]\nType=Application\nName={}\nExec=\"{}\" %u\nTerminal=false\n"
		    "NoDisplay=true\nMimeType=x-scheme-handler/{};\n",
		    scheme, exe, scheme);
		if (!SaveStringFile(desktopPath, content))
		{
			return false;
		}
		const String mime = Format("x-scheme-handler/{}", scheme);
		return SpawnDetached({"xdg-mime", "default", fileName.c_str(), mime.c_str()}, true);
	}

	StringView LinuxPlatformPaths::GetCurrentPath()
	{
		static String path;
		path.resize(GetMaxPathLength());
		if (getcwd(path.data(), path.size()) != nullptr)
		{
			path.resize(std::strlen(path.data()));
		}
		else
		{
			path.clear();
		}
		return path;
	}

	bool LinuxPlatformPaths::SetCurrentPath(StringView path)
	{
		return chdir(path.data()) == 0;
	}

#elif P_PLATFORM_MACOS

	StringView MacPlatformPaths::GetExecutableFile()
	{
		static String filePath;
		if (filePath.empty())
		{
			TFixedString<GetMaxPathLength(), char> rawPath{};
			u32 size = u32(rawPath.size());
			if (_NSGetExecutablePath(rawPath.data(), &size) != 0)
			{
				// Failed to retrive a path
				return {};
			}

			filePath = Strings::Convert<String>(
			    TStringView<char>{rawPath.data(), Strings::Length(rawPath.data())});
		}
		return filePath;
	}
	StringView MacPlatformPaths::GetExecutablePath()
	{
		return GetParentPath(GetExecutableFile());
	}

	StringView MacPlatformPaths::GetBasePath()
	{
		return GetExecutablePath();
	}

	StringView MacPlatformPaths::GetUserTempPath()
	{
		// Use $TMPDIR if its set otherwise fallback to /var/tmp as Windows defaults to %TEMP% which
		// does not get cleared on reboot.
		static String userTempPath;
		if (userTempPath.empty())
		{
			const char* dirValue = std::getenv("TMPDIR");
			if (dirValue)
			{
				userTempPath = Strings::Convert<String>(TStringView<char>{dirValue});
			}
			else
			{
				userTempPath = "/var/tmp";
			}
		}
		return userTempPath;
	}

	StringView MacPlatformPaths::GetUserHomePath()
	{
		static String userHomePath;
		if (userHomePath.empty())
		{
			// Try user $HOME var first
			const char* dirValue = std::getenv("HOME");
			if (dirValue && dirValue[0] != '\0')
			{
				userHomePath = Strings::Convert<String>(TStringView<char>{dirValue});
			}
			else
			{
				struct passwd* userInfo = getpwuid(geteuid());
				if (userInfo && userInfo->pw_dir && userInfo->pw_dir[0] != '\0')
				{
					userHomePath = Strings::Convert<String>(TStringView<char>{userInfo->pw_dir});
				}
				else
				{
					userHomePath = GetUserTempPath();
					p::Warning(
					    "Could get determine user home directory. Using temporary directory: {}",
					    userHomePath);
				}
			}
		}
		return userHomePath;
	}

	StringView MacPlatformPaths::GetUserPath()
	{
		static String userPath;
		if (userPath.empty())
		{
			userPath = RunProcessOutput({"xdg-user-dir", "DOCUMENTS"});
			if (!userPath.empty())
			{
				userPath.push_back('/');
			}

			// if xdg-user-dir did not work, use $HOME
			if (userPath.empty())
			{
				userPath = PlatformPaths::GetUserHomePath();
				AppendToPath(userPath, "Documents");
			}
		}
		return userPath;
	}

	StringView MacPlatformPaths::GetUserDownloadsPath()
	{
		static String downloadsPath;
		if (downloadsPath.empty())
		{
			downloadsPath = RunProcessOutput({"xdg-user-dir", "DOWNLOAD"});
			if (downloadsPath.empty())
			{
				downloadsPath = GetUserHomePath();
				AppendToPath(downloadsPath, "Downloads");
			}
		}
		return downloadsPath;
	}

	StringView MacPlatformPaths::GetUserSettingsPath()
	{
		return GetAppSettingsPath();
	}

	StringView MacPlatformPaths::GetAppSettingsPath()
	{
		// Where pipe stores settings and configuration data.
		// On linux this is $HOME/.config/
		static String appSettingsPath;
		if (appSettingsPath.empty())
		{
			appSettingsPath = PlatformPaths::GetUserHomePath();
			AppendToPath(appSettingsPath, ".config/");
		}
		return appSettingsPath;
	}


	StringView MacPlatformPaths::GetCurrentPath()
	{
		static String path;
		path.resize(GetMaxPathLength());
		if (getcwd(path.data(), path.size()) != nullptr)
		{
			path.resize(std::strlen(path.data()));
		}
		else
		{
			path.clear();
		}
		return path;
	}

	bool MacPlatformPaths::SetCurrentPath(StringView path)
	{
		return chdir(path.data()) == 0;
	}

	void MacPlatformPaths::ShowFolder(StringView path)
	{
		if (!Exists(path))
		{
			return;
		}

		P_NotImplemented;
		return;
	}

	bool MacPlatformPaths::OpenUrl(StringView url)
	{
		if (url.empty())
		{
			return false;
		}
		const String target{url};
		return SpawnDetached({"open", target.c_str()});
	}

	bool MacPlatformPaths::RegisterLinkProtocol(StringView scheme, StringView executable)
	{
		(void)scheme;
		(void)executable;
		// macOS registers URL schemes in the bundle Info.plist, not at runtime.
		return false;
	}

#endif
}    // namespace p
