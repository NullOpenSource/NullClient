#ifndef GAME_CLIENT_NULL_RECENT_H
#define GAME_CLIENT_NULL_RECENT_H

#include <engine/serverbrowser.h>

#include <game/client/component.h>

#include <cstdint>
#include <vector>

/**
 * Recent servers: remembers the servers you actually connected to, newest first.
 *
 * Stored in the save directory (null_recent.cfg) next to null_warlist.cfg so it
 * survives updates. Feeds both the start-screen "Last server" quick-connect card
 * and the server browser's Recent tab.
 */
class CNullRecent : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnStateChange(int NewState, int OldState) override;
	void OnRender() override;

	static constexpr int MAX_ENTRIES = 24;

	struct SEntry
	{
		char m_aAddress[NETADDR_MAXSTRSIZE] = {};
		char m_aName[64] = {};
		char m_aMap[64] = {};
		char m_aGameType[32] = {};
		int64_t m_LastJoined = 0; // unix seconds
	};

	const std::vector<SEntry> &Entries() const { return m_vEntries; }
	bool Empty() const { return m_vEntries.empty(); }
	const SEntry *Latest() const { return m_vEntries.empty() ? nullptr : &m_vEntries[0]; }

	void Record(const char *pAddress, const char *pName, const char *pMap, const char *pGameType);
	bool Remove(int Index);
	void Clear();

	/** Matches a stored address against the live server browser list, if currently known. */
	const CServerInfo *FindLiveServer(const char *pAddress) const;

	void Save() const;
	void Load();

private:
	std::vector<SEntry> m_vEntries;
	bool m_RecordedThisSession = false;
	bool m_RecordedFullInfo = false;

	static void SanitizeField(char *pDst, size_t DstSize, const char *pSrc);
};

#endif // GAME_CLIENT_NULL_RECENT_H
