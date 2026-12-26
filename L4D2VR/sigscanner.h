#pragma once
#include <Windows.h>
#include <psapi.h>
#include <vector>
#include <sstream>

class SigScanner
{
public:
	// Offsets of the first matches (at most `limit`) of a signature in a module.
	static std::vector<int> FindAll(const std::string &moduleName, const std::string &signature, size_t limit)
	{
		std::vector<int> found;
		HMODULE hModule = GetModuleHandle(moduleName.c_str());
		MODULEINFO moduleInfo;
		if (!hModule || !GetModuleInformation(GetCurrentProcess(), hModule, &moduleInfo, sizeof(moduleInfo)))
			return found;

		std::vector<int> pattern;
		std::stringstream ss(signature);
		std::string sigByte;
		while (ss >> sigByte)
			pattern.push_back(sigByte[0] == '?' ? -1 : static_cast<int>(strtoul(sigByte.c_str(), NULL, 16)));

		const uint8_t *bytes = static_cast<const uint8_t *>(moduleInfo.lpBaseOfDll);
		const int last = static_cast<int>(moduleInfo.SizeOfImage) - static_cast<int>(pattern.size());
		for (int i = 0; i <= last && found.size() < limit; ++i)
		{
			size_t j = 0;
			while (j < pattern.size() && (pattern[j] == -1 || bytes[i + j] == pattern[j]))
				++j;
			if (j == pattern.size())
				found.push_back(i);
		}
		return found;
	}

	// Address of the only match, or nullptr. For optional hooks: a guess would hook the wrong code.
	static void *FindUnique(const std::string &moduleName, const std::string &signature)
	{
		const std::vector<int> found = FindAll(moduleName, signature, 2);
		if (found.size() != 1)
			return nullptr;
		return reinterpret_cast<uint8_t *>(GetModuleHandle(moduleName.c_str())) + found[0];
	}

	// Returns 0 if current offset matches, -1 if no matches found.
	// A value > 0 is the new offset.
	static int VerifyOffset(std::string moduleName, int currentOffset, std::string signature, int sigOffset = 0)
	{
		HMODULE hModule = GetModuleHandle(moduleName.c_str());
		MODULEINFO moduleInfo;
		GetModuleInformation(GetCurrentProcess(), hModule, &moduleInfo, sizeof(moduleInfo));

		uint8_t *bytes = (uint8_t *)moduleInfo.lpBaseOfDll;

		std::vector<int> pattern;

		std::stringstream ss(signature);
		std::string sigByte;
		while (ss >> sigByte)
		{
			if (sigByte == "?" || sigByte == "??")
				pattern.push_back(-1);
			else
				pattern.push_back(strtoul(sigByte.c_str(), NULL, 16));
		}

		int patternLen = pattern.size();

		// Check if current offset is good
		bool offsetMatchesSig = true;
		for (int i = 0; i < patternLen; ++i)
		{
			if ( (bytes[currentOffset - sigOffset + i] != pattern[i]) && (pattern[i] != -1) )
			{
				offsetMatchesSig = false;
				break;
			}
		}

		if (offsetMatchesSig)
			return 0;

		// Scan the dll for new offset
		for (int i = 0; i + patternLen <= static_cast<int>(moduleInfo.SizeOfImage); ++i)
		{
			bool found = true;
			for (int j = 0; j < patternLen; ++j)
			{
				if ((bytes[i + j] != pattern[j]) && (pattern[j] != -1))
				{
					found = false;
					break;
				}
			}
			if (found)
			{
				return i + sigOffset;
			}
		}
		return -1;

	}
};