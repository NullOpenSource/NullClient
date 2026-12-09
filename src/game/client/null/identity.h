#ifndef GAME_CLIENT_NULL_IDENTITY_H
#define GAME_CLIENT_NULL_IDENTITY_H

// Keep a profile stable within a connection, and never repeat it on reconnect.
inline int NullNextIdentity(int Previous, unsigned Seed)
{
	return 1 + (Previous + Seed % 2) % 3;
}

struct SNullIdentityPreset
{
	int m_DDNetVersion;
	const char *m_pVersionStr;
	const char *m_pTaterStr;
	const char *m_pBestClientStr;
	const char *m_pBestClientExeSize;
};

// Official upstream release metadata:
// - DDNet 20.2 (update.ddnet.org; official release builds omit GIT_SHORTREV_HASH)
// - TClient V10.9.0 (TaterClient/TClient tag V10.9.0, commit 6b4118bf0ec86822dea43cc3e97b0645ddd1f625, DDNet 20.1)
// - BestClient v3.1.1 (BestProjectTeam/BestClient tag v3.1.1, commit cf192e3fb8590dbe2e4f66a191aa6616beff6975, DDNet 20.1.1,
//   official Windows DDNet.exe = 26206720 bytes)
inline const SNullIdentityPreset &NullIdentityPreset(int Profile)
{
	static constexpr SNullIdentityPreset s_Ddnet = {
		20020,
		"DDNet 20.2",
		nullptr,
		nullptr,
		nullptr,
	};
	static constexpr SNullIdentityPreset s_TClient = {
		20010,
		"TClient 10.9.0 (6b4118bf0ec86822dea43cc3e97b0645)",
		"10.9.0 built on Sep 10 2026, 18:01:56",
		nullptr,
		nullptr,
	};
	static constexpr SNullIdentityPreset s_BestClient = {
		20011,
		"BestClient 3.1.1 stable-beta (cf192e3fb8590dbe2e4f66a191aa6616)",
		"3.1.1 stable-beta built on Nov 10 2026, 10:12:24",
		"3.1.1 stable-beta built on Nov 10 2026, 10:12:24",
		"26206720",
	};
	if(Profile == 2)
		return s_TClient;
	if(Profile == 3)
		return s_BestClient;
	return s_Ddnet;
}

// Match NETMSG_WHATIS UUID visibility to the active client identity profile so
// stock DDNet does not advertise TClient/BestClient UUIDs and TClient does not
// advertise BestClient UUIDs.
inline bool NullIdentityAllowsClientUuid(int Profile, bool CustomTClient, bool IsTClientUuid, bool IsBestClientUuid)
{
	if(IsBestClientUuid)
		return Profile == 3;
	if(IsTClientUuid)
		return Profile == 2 || Profile == 3 || (Profile == 0 && CustomTClient);
	return true;
}
#endif
