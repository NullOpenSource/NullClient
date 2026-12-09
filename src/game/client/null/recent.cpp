#include "recent.h"

#include <base/io.h>
#include <base/mem.h>
#include <base/net.h>
#include <base/str.h>

#include <engine/client.h>
#include <engine/shared/linereader.h>
#include <engine/storage.h>

#include <game/client/gameclient.h>

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <ctime>

static const char *RECENT_FILE = "null_recent.cfg";

void CNullRecent::SanitizeField(char *pDst, size_t DstSize, const char *pSrc)
{
	if(DstSize == 0)
		return;
	if(pSrc == nullptr)
	{
		pDst[0] = '\0';
		return;
	}
	size_t Out = 0;
	for(size_t i = 0; pSrc[i] != '\0' && Out + 1 < DstSize; i++)
	{
		char c = pSrc[i];
		if(c == '\t' || c == '\r' || c == '\n')
			c = ' ';
		pDst[Out++] = c;
	}
	pDst[Out] = '\0';
}

void CNullRecent::OnInit()
{
	Load();
}

void CNullRecent::OnStateChange(int NewState, int OldState)
{
	if(NewState != IClient::STATE_ONLINE)
	{
		m_RecordedThisSession = false;
		m_RecordedFullInfo = false;
	}
}

void CNullRecent::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE || DemoPlayer()->IsPlaying())
		return;
	if(m_RecordedThisSession && m_RecordedFullInfo)
		return;

	const CServerInfo &Info = Client()->ServerInfo();
	const char *pAddr = Info.m_aAddress[0] != '\0' ? Info.m_aAddress : Client()->ConnectAddressString();
	if(pAddr == nullptr || pAddr[0] == '\0')
		return;

	const bool HasName = Info.m_aName[0] != '\0';
	if(m_RecordedThisSession && !HasName)
		return;

	Record(pAddr, Info.m_aName, Info.m_aMap, Info.m_aGameType);
	m_RecordedThisSession = true;
	m_RecordedFullInfo = HasName;
}

void CNullRecent::Record(const char *pAddress, const char *pName, const char *pMap, const char *pGameType)
{
	if(pAddress == nullptr || pAddress[0] == '\0')
		return;

	SEntry Entry;
	SanitizeField(Entry.m_aAddress, sizeof(Entry.m_aAddress), pAddress);
	if(Entry.m_aAddress[0] == '\0')
		return;
	SanitizeField(Entry.m_aName, sizeof(Entry.m_aName), pName);
	SanitizeField(Entry.m_aMap, sizeof(Entry.m_aMap), pMap);
	SanitizeField(Entry.m_aGameType, sizeof(Entry.m_aGameType), pGameType);
	Entry.m_LastJoined = (int64_t)std::time(nullptr);

	for(size_t i = 0; i < m_vEntries.size(); i++)
	{
		if(str_comp_nocase(m_vEntries[i].m_aAddress, Entry.m_aAddress) == 0)
		{
			// Preserve previous cached metadata if the new snapshot hasn't populated it yet.
			if(Entry.m_aName[0] == '\0')
				str_copy(Entry.m_aName, m_vEntries[i].m_aName);
			if(Entry.m_aMap[0] == '\0')
				str_copy(Entry.m_aMap, m_vEntries[i].m_aMap);
			if(Entry.m_aGameType[0] == '\0')
				str_copy(Entry.m_aGameType, m_vEntries[i].m_aGameType);
			m_vEntries.erase(m_vEntries.begin() + i);
			break;
		}
	}

	m_vEntries.insert(m_vEntries.begin(), Entry);
	if((int)m_vEntries.size() > MAX_ENTRIES)
		m_vEntries.resize(MAX_ENTRIES);

	Save();
}

bool CNullRecent::Remove(int Index)
{
	if(Index < 0 || Index >= (int)m_vEntries.size())
		return false;
	m_vEntries.erase(m_vEntries.begin() + Index);
	Save();
	return true;
}

void CNullRecent::Clear()
{
	if(m_vEntries.empty())
		return;
	m_vEntries.clear();
	Save();
}

const CServerInfo *CNullRecent::FindLiveServer(const char *pAddress) const
{
	if(pAddress == nullptr || pAddress[0] == '\0')
		return nullptr;

	NETADDR TargetAddr;
	const bool HasParsedAddr = net_addr_from_str(&TargetAddr, pAddress) == 0;

	const int Num = ServerBrowser()->NumServers();
	for(int i = 0; i < Num; i++)
	{
		const CServerInfo *pInfo = ServerBrowser()->Get(i);
		if(pInfo == nullptr)
			continue;
		if(str_comp_nocase(pInfo->m_aAddress, pAddress) == 0)
			return pInfo;
		if(HasParsedAddr)
		{
			for(int a = 0; a < pInfo->m_NumAddresses; a++)
			{
				if(net_addr_comp(&pInfo->m_aAddresses[a], &TargetAddr) == 0)
					return pInfo;
			}
		}
	}
	return nullptr;
}

void CNullRecent::Save() const
{
	IOHANDLE File = Storage()->OpenFile(RECENT_FILE, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return;

	char aLine[512];
	for(const SEntry &Entry : m_vEntries)
	{
		str_format(aLine, sizeof(aLine), "%s\t%s\t%s\t%s\t%" PRId64 "\n",
			Entry.m_aAddress, Entry.m_aName, Entry.m_aMap, Entry.m_aGameType, Entry.m_LastJoined);
		io_write(File, aLine, str_length(aLine));
	}
	io_close(File);
}

void CNullRecent::Load()
{
	m_vEntries.clear();
	IOHANDLE File = Storage()->OpenFile(RECENT_FILE, IOFLAG_READ, IStorage::TYPE_SAVE);
	if(!File)
		File = Storage()->OpenFile(RECENT_FILE, IOFLAG_READ, IStorage::TYPE_ALL);
	if(!File)
		return;

	CLineReader Reader;
	if(Reader.OpenFile(File))
	{
		while(const char *pLine = Reader.Get())
		{
			if(pLine[0] == '\0' || pLine[0] == '#')
				continue;
			if((int)m_vEntries.size() >= MAX_ENTRIES)
				break;

			SEntry Entry;
			const char *pCur = pLine;
			const auto ReadField = [&](char *pOut, size_t OutSize) {
				const char *pTab = str_find(pCur, "\t");
				if(pTab)
				{
					const size_t Len = std::min((size_t)(pTab - pCur), OutSize - 1);
					mem_copy(pOut, pCur, Len);
					pOut[Len] = '\0';
					pCur = pTab + 1;
				}
				else
				{
					str_copy(pOut, pCur, OutSize);
					pCur += str_length(pCur);
				}
			};

			ReadField(Entry.m_aAddress, sizeof(Entry.m_aAddress));
			ReadField(Entry.m_aName, sizeof(Entry.m_aName));
			ReadField(Entry.m_aMap, sizeof(Entry.m_aMap));
			ReadField(Entry.m_aGameType, sizeof(Entry.m_aGameType));
			char aTs[32] = {};
			ReadField(aTs, sizeof(aTs));
			Entry.m_LastJoined = str_toint64_base(aTs, 10);

			if(Entry.m_aAddress[0] != '\0')
				m_vEntries.push_back(Entry);
		}
	}
}
