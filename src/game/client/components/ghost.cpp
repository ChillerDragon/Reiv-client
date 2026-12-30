/* (c) Rajh, Redix and Sushi. */

#include "ghost.h"

#include <base/log.h>
#include <base/io.h>
#include <base/mem.h>
#include <base/process.h>
#include <base/time.h>
#include <base/hash.h>
#include <base/bytes.h>

#include <charconv>
#include <algorithm>
#include <string_view>

#include <engine/engine.h>
#include <engine/ghost.h>
#include <engine/graphics.h>
#include <engine/http.h>
#include <engine/shared/jobs.h>
#include <engine/shared/config.h>
#include <engine/storage.h>

#include <game/client/components/menus.h>
#include <game/client/components/players.h>
#include <game/client/components/skins.h>
#include <game/client/gameclient.h>
#include <game/client/local_profile.h>
#include <game/client/race.h>

const char *CGhost::ms_pGhostDir = "ghosts";

class CGhostCloudScanJob : public IJob
{
	IStorage *m_pStorage;
	std::unordered_map<std::string, unsigned> m_MapSessions;
	std::vector<CGhost::SCloudGhostFile> m_vFiles;

	static int Collect(const CFsFileInfo *pInfo, int IsDir, int StorageType, void *pUser)
	{
		auto *pSelf = static_cast<CGhostCloudScanJob *>(pUser);
		if(IsDir || !pInfo->m_pName || !str_endswith(pInfo->m_pName, ".gho") || str_startswith(pInfo->m_pName, "rise-cloud-"))
			return 0;
		char aPath[IO_MAX_PATH_LENGTH];
		str_format(aPath, sizeof(aPath), "%s/%s", CGhost::ms_pGhostDir, pInfo->m_pName);
		IOHANDLE File = pSelf->m_pStorage->OpenFile(aPath, IOFLAG_READ, StorageType);
		if(!File)
			return 0;
		const long Length = io_length(File);
		unsigned char aHeader[133]{};
		const bool HeaderRead = Length > 105 && io_read(File, aHeader, 101) == 101;
		const bool ShaRead = !HeaderRead || aHeader[8] != 6 || io_read(File, aHeader + 101, 32) == 32;
		io_close(File);
		if(!HeaderRead || !ShaRead || mem_comp(aHeader, "TWGHOST", 7) != 0 || aHeader[7] != 0 ||
			aHeader[8] < 4 || aHeader[8] > 6 ||
			!mem_has_null(reinterpret_cast<const char *>(aHeader + 9), MAX_NAME_LENGTH) ||
			!mem_has_null(reinterpret_cast<const char *>(aHeader + 25), 64) || bytes_be_to_uint(aHeader + 93) == 0)
			return 0;

		CGhost::SCloudGhostFile Candidate;
		Candidate.m_Path = aPath;
		Candidate.m_Modified = pInfo->m_TimeModified;
		Candidate.m_Ticks = bytes_be_to_uint(aHeader + 93);
		if(aHeader[8] == 6)
		{
			SHA256_DIGEST Digest;
			mem_copy(Digest.data, aHeader + 101, sizeof(Digest.data));
			char aHash[SHA256_MAXSTRSIZE];
			sha256_str(Digest, aHash, sizeof(aHash));
			Candidate.m_MapHash = aHash;
		}
		else
		{
			const std::string Name = pInfo->m_pName;
			const size_t Dot = Name.rfind(".gho");
			if(Dot != std::string::npos && Dot >= 65 && Name[Dot - 65] == '_')
			{
				const std::string_view Hash(Name.data() + Dot - 64, 64);
				if(Hash.find_first_not_of("0123456789abcdef") == std::string_view::npos)
					Candidate.m_MapHash = Hash;
			}
		}
		if(const auto It = pSelf->m_MapSessions.find(Candidate.m_MapHash); It != pSelf->m_MapSessions.end())
			Candidate.m_MapSessions = It->second;
		pSelf->m_vFiles.push_back(std::move(Candidate));
		return 0;
	}

protected:
	void Run() override
	{
		m_pStorage->ListDirectoryInfo(IStorage::TYPE_SAVE, CGhost::ms_pGhostDir, Collect, this);
		std::sort(m_vFiles.begin(), m_vFiles.end(), [](const auto &Left, const auto &Right) {
			if(Left.m_MapSessions != Right.m_MapSessions)
				return Left.m_MapSessions > Right.m_MapSessions;
			if(Left.m_Ticks != Right.m_Ticks)
				return Left.m_Ticks > Right.m_Ticks;
			if(Left.m_Modified != Right.m_Modified)
				return Left.m_Modified > Right.m_Modified;
			return Left.m_Path < Right.m_Path;
		});
	}

public:
	CGhostCloudScanJob(IStorage *pStorage, std::unordered_map<std::string, unsigned> MapSessions) :
		m_pStorage(pStorage), m_MapSessions(std::move(MapSessions)) {}
	const auto &Files() const { return m_vFiles; }
};

class CGhostCloudReadJob : public IJob
{
	IStorage *m_pStorage;
	std::string m_Path;
	std::vector<unsigned char> m_vData;

protected:
	void Run() override
	{
		IOHANDLE File = m_pStorage->OpenFile(m_Path.c_str(), IOFLAG_READ, IStorage::TYPE_SAVE);
		if(!File)
			return;
		const long Length = io_length(File);
		if(Length > 8 && Length <= 2 * 1024 * 1024)
		{
			m_vData.resize(Length);
			if(io_read(File, m_vData.data(), m_vData.size()) != m_vData.size())
				m_vData.clear();
		}
		io_close(File);
	}

public:
	CGhostCloudReadJob(IStorage *pStorage, std::string Path) : m_pStorage(pStorage), m_Path(std::move(Path)) {}
	const std::vector<unsigned char> &Data() const { return m_vData; }
};

void CGhost::LoadMapSessions()
{
	if(m_MapSessionsLoaded)
		return;
	m_MapSessionsLoaded = true;
	IOHANDLE File = Storage()->OpenFile("rise-ghost-map-sessions.txt", IOFLAG_READ, IStorage::TYPE_SAVE);
	if(!File)
		return;
	const long Length = io_length(File);
	if(Length < 0 || Length > 512 * 1024)
	{
		io_close(File);
		return;
	}
	std::string Data(Length, '\0');
	const bool Read = io_read(File, Data.data(), Data.size()) == Data.size();
	io_close(File);
	if(!Read)
		return;
	for(size_t Pos = 0; Pos < Data.size() && m_MapSessions.size() < 4096;)
	{
		const size_t End = Data.find('\n', Pos);
		const std::string_view Line(Data.data() + Pos, (End == std::string::npos ? Data.size() : End) - Pos);
		Pos = End == std::string::npos ? Data.size() : End + 1;
		if(Line.size() < 66 || Line[64] != ' ' || Line.substr(0, 64).find_first_not_of("0123456789abcdef") != std::string_view::npos)
			continue;
		unsigned Count = 0;
		const auto Parsed = std::from_chars(Line.data() + 65, Line.data() + Line.size(), Count);
		if(Parsed.ec == std::errc{} && Parsed.ptr == Line.data() + Line.size() && Count <= 1'000'000)
			m_MapSessions.emplace(std::string(Line.substr(0, 64)), Count);
	}
}

void CGhost::SaveMapSessions() const
{
	const std::string Temporary = "rise-ghost-map-sessions.txt.tmp";
	IOHANDLE File = Storage()->OpenFile(Temporary.c_str(), IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return;
	std::vector<std::pair<std::string, unsigned>> vOrdered(m_MapSessions.begin(), m_MapSessions.end());
	std::sort(vOrdered.begin(), vOrdered.end());
	bool Written = true;
	for(const auto &[Hash, Count] : vOrdered)
	{
		char aLine[96];
		str_format(aLine, sizeof(aLine), "%s %u\n", Hash.c_str(), Count);
		if(io_write(File, aLine, str_length(aLine)) != str_length(aLine))
		{
			Written = false;
			break;
		}
	}
	const bool Closed = io_close(File) == 0;
	if(Written && Closed)
	{
		if(!Storage()->RenameFile(Temporary.c_str(), "rise-ghost-map-sessions.txt", IStorage::TYPE_SAVE))
			Storage()->RemoveFile(Temporary.c_str(), IStorage::TYPE_SAVE);
	}
	else
		Storage()->RemoveFile(Temporary.c_str(), IStorage::TYPE_SAVE);
}

void CGhost::UpdateCloudSync()
{
	constexpr size_t MaxGhostSize = 2 * 1024 * 1024;
	constexpr unsigned char aMagic[] = {'T', 'W', 'G', 'H', 'O', 'S', 'T', 0};
	auto &Sync = GameClient()->m_LocalProfile.Sync();
	const std::string Account = Sync.CloudGhostAccount();
	if(Account != m_CloudSyncAccount)
	{
		if(m_pCloudSyncRequest)
			m_pCloudSyncRequest->Abort();
		m_pCloudSyncRequest.reset();
		m_vCloudSyncDownloads.clear();
		m_CloudSyncDownloading.clear();
		m_CloudSyncListing = false;
		m_CloudSyncListingMap.clear();
		m_CloudSyncUploading = false;
		m_CloudSyncAccount = Account;
		m_CloudSyncMap.clear();
		m_CloudSyncListingMap.clear();
		m_CloudSyncListed = false;
		m_CloudSyncAllListed = false;
		m_CloudSyncRetryAt = 0;
		m_CloudUploadsRemaining = 50;
		m_vCloudLocalUploads.clear();
		m_CloudKnownGhosts.clear();
		m_CloudScannedPaths.clear();
		if(m_pCloudScanJob)
			m_pCloudScanJob->Abort();
		if(m_pCloudReadJob)
			m_pCloudReadJob->Abort();
		m_pCloudScanJob.reset();
		m_pCloudReadJob.reset();
		m_CloudScanStarted = false;
	}
	if(Account.empty())
		return;
	if(!m_CloudScanStarted)
	{
		LoadMapSessions();
		m_pCloudScanJob = std::make_shared<CGhostCloudScanJob>(Storage(), m_MapSessions);
		Engine()->AddJob(m_pCloudScanJob);
		m_CloudScanStarted = true;
	}
	if(m_pCloudScanJob && m_pCloudScanJob->Done())
	{
		if(m_pCloudScanJob->State() == IJob::STATE_DONE)
			for(const auto &File : m_pCloudScanJob->Files())
			{
				m_vCloudLocalUploads.push_back(File);
				m_CloudScannedPaths.insert(File.m_Path);
			}
		m_pCloudScanJob.reset();
	}

	std::string MapHash;
	if(GameClient()->Map()->IsLoaded())
	{
		char aMapHash[SHA256_MAXSTRSIZE];
		sha256_str(GameClient()->Map()->Sha256(), aMapHash, sizeof(aMapHash));
		MapHash = aMapHash;
	}
	if(MapHash != m_CloudSyncMap)
	{
		if(m_pCloudSyncRequest && m_CloudSyncListing && !m_CloudSyncListingMap.empty() && m_CloudSyncListingMap != MapHash)
		{
			m_pCloudSyncRequest->Abort();
			m_pCloudSyncRequest.reset();
			m_CloudSyncListing = false;
			m_CloudSyncListingMap.clear();
		}
		m_CloudSyncMap = MapHash;
		m_CloudSyncListed = false;
		m_CloudSyncRetryAt = 0;
	}
	const auto Start = [&](const std::string &Path, const unsigned char *pData, size_t Size) {
		m_pCloudSyncRequest = Sync.GhostRequest(Path, pData, Size);
		if(m_pCloudSyncRequest)
			Http()->Run(m_pCloudSyncRequest);
	};
	const auto LocalPath = [](const std::string &Id) {
		return std::string(ms_pGhostDir) + "/rise-cloud-" + Id + ".gho";
	};
	const auto ContentHash = [](const unsigned char *pData, size_t Size) {
		char aHash[SHA256_MAXSTRSIZE];
		sha256_str(sha256(pData, Size), aHash, sizeof(aHash));
		return std::string(aHash);
	};
	if(m_pCloudSyncRequest && m_pCloudSyncRequest->Done())
	{
		const bool Success = m_pCloudSyncRequest->State() == EHttpState::DONE && m_pCloudSyncRequest->StatusCode() == 200;
		unsigned char *pData = nullptr;
		size_t Size = 0;
		if(Success)
			m_pCloudSyncRequest->Result(&pData, &Size);
		const int Status = m_pCloudSyncRequest->State() == EHttpState::DONE ? m_pCloudSyncRequest->StatusCode() : 0;
		if(m_CloudSyncUploading)
		{
			if(Success)
			{
				m_CloudKnownGhosts.insert(m_CloudSyncDownloading);
				if(m_CloudUploadsRemaining > 0)
					--m_CloudUploadsRemaining;
				if(!m_vCloudLocalUploads.empty() && m_vCloudLocalUploads.front().m_Path == m_CloudSyncUploadPath)
					m_vCloudLocalUploads.erase(m_vCloudLocalUploads.begin());
				m_CloudSyncRetryAt = 0;
			}
			else if(Status == 409)
			{
				m_CloudUploadsRemaining = 0;
				m_vCloudLocalUploads.clear();
			}
			else
				m_CloudSyncRetryAt = time_timestamp() + 60;
			m_CloudSyncUploading = false;
			m_CloudSyncDownloading.clear();
			m_CloudSyncUploadPath.clear();
		}
		else if(m_CloudSyncListing)
		{
			bool ValidList = Success && Size <= 50 * 65 && Size % 65 == 0 && (!Size || pData != nullptr);
			std::vector<std::string> vNewDownloads;
			if(ValidList)
			{
				const std::string_view List = Size ? std::string_view(reinterpret_cast<const char *>(pData), Size) : std::string_view{};
				for(size_t Pos = 0; Pos < List.size(); Pos += 65)
				{
					const auto Id = List.substr(Pos, 64);
					if(List[Pos + 64] != '\n' || Id.find_first_not_of("0123456789abcdef") != std::string_view::npos)
					{
						ValidList = false;
						vNewDownloads.clear();
						break;
					}
					m_CloudKnownGhosts.emplace(std::string(Id));
					if(!Storage()->FileExists(LocalPath(std::string(Id)).c_str(), IStorage::TYPE_SAVE))
					{
						const std::string Hash(Id);
						if(std::find(m_vCloudSyncDownloads.begin(), m_vCloudSyncDownloads.end(), Hash) == m_vCloudSyncDownloads.end())
							vNewDownloads.push_back(Hash);
					}
				}
			}
			m_CloudSyncListing = false;
			if(ValidList)
			{
				if(!m_CloudSyncListingMap.empty())
					m_vCloudSyncDownloads.insert(m_vCloudSyncDownloads.begin(), vNewDownloads.begin(), vNewDownloads.end());
				else
					m_vCloudSyncDownloads.insert(m_vCloudSyncDownloads.end(), vNewDownloads.begin(), vNewDownloads.end());
			}
			if(m_CloudSyncListingMap.empty())
			{
				m_CloudSyncAllListed = ValidList;
				if(ValidList)
					m_CloudUploadsRemaining = 50 - std::min<size_t>(50, m_CloudKnownGhosts.size());
			}
			else
				m_CloudSyncListed = ValidList;
			m_CloudSyncRetryAt = ValidList ? 0 : time_timestamp() + 60;
			m_CloudSyncListingMap.clear();
		}
		else if(!m_CloudSyncDownloading.empty())
		{
			if(Success && Size > sizeof(aMagic) && Size <= MaxGhostSize &&
				mem_comp(pData, aMagic, sizeof(aMagic)) == 0 && ContentHash(pData, Size) == m_CloudSyncDownloading)
			{
				m_CloudKnownGhosts.insert(m_CloudSyncDownloading);
				Storage()->CreateFolder(ms_pGhostDir, IStorage::TYPE_SAVE);
				const std::string File = LocalPath(m_CloudSyncDownloading);
				const std::string Temporary = File + ".tmp";
				if(IOHANDLE Out = Storage()->OpenFile(Temporary.c_str(), IOFLAG_WRITE, IStorage::TYPE_SAVE))
				{
					const bool Written = io_write(Out, pData, Size) == Size;
					const bool Closed = io_close(Out) == 0;
					if(Written && Closed && Storage()->RenameFile(Temporary.c_str(), File.c_str(), IStorage::TYPE_SAVE))
						m_CloudSyncChanged = true;
					else
						Storage()->RemoveFile(Temporary.c_str(), IStorage::TYPE_SAVE);
				}
			}
			if(!Success)
			{
				m_vCloudSyncDownloads.push_back(m_CloudSyncDownloading);
				m_CloudSyncRetryAt = time_timestamp() + 60;
			}
			m_CloudSyncDownloading.clear();
		}
		m_pCloudSyncRequest.reset();
	}
	if(m_pCloudSyncRequest)
		return;
	if(time_timestamp() < m_CloudSyncRetryAt)
		return;
	if(!m_CloudSyncListing && (!m_CloudSyncAllListed || (!MapHash.empty() && !m_CloudSyncListed)))
	{
		m_CloudSyncListing = true;
		m_CloudSyncListingMap = m_CloudSyncAllListed ? MapHash : "";
		Start(m_CloudSyncListingMap.empty() ? "" : "?map_sha256=" + m_CloudSyncListingMap, nullptr, 0);
		return;
	}
	if(!m_vCloudSyncDownloads.empty())
	{
		m_CloudSyncDownloading = std::move(m_vCloudSyncDownloads.front());
		m_vCloudSyncDownloads.erase(m_vCloudSyncDownloads.begin());
		Start("/" + m_CloudSyncDownloading, nullptr, 0);
		return;
	}
	if(m_CloudSyncChanged && GameClient()->Map()->IsLoaded() && m_CloudSyncAllListed &&
		(MapHash.empty() || m_CloudSyncListed))
	{
		m_CloudSyncChanged = false;
		GameClient()->m_Menus.MarkCloudGhostsChanged();
	}
	if(m_CloudSyncUploading)
		return;
	if(time_timestamp() < m_CloudSyncRetryAt)
		return;
	if(MapHash.size() == 64)
	{
		auto *pOwn = GameClient()->m_Menus.GetOwnGhost();
		if(pOwn && pOwn->HasFile() && m_CloudScannedPaths.insert(pOwn->m_aFilename).second)
		{
			SCloudGhostFile Candidate;
			Candidate.m_Path = pOwn->m_aFilename;
			Candidate.m_MapHash = MapHash;
			if(const auto It = m_MapSessions.find(MapHash); It != m_MapSessions.end())
				Candidate.m_MapSessions = It->second;
			Storage()->RetrieveTimes(pOwn->m_aFilename, IStorage::TYPE_SAVE, nullptr, &Candidate.m_Modified);
			m_vCloudLocalUploads.push_back(std::move(Candidate));
		}
	}
	if(!m_CloudSyncAllListed || m_CloudUploadsRemaining == 0 || m_vCloudLocalUploads.empty())
		return;
	if(m_pCloudReadJob && m_pCloudReadJob->Done())
	{
		if(m_pCloudReadJob->State() == IJob::STATE_DONE && !m_vCloudLocalUploads.empty())
		{
			const auto &vData = m_pCloudReadJob->Data();
			if(vData.size() > sizeof(aMagic) && vData.size() <= MaxGhostSize && mem_comp(vData.data(), aMagic, sizeof(aMagic)) == 0)
			{
				const std::string Hash = ContentHash(vData.data(), vData.size());
				if(m_CloudKnownGhosts.contains(Hash))
					m_vCloudLocalUploads.erase(m_vCloudLocalUploads.begin());
				else
				{
					m_CloudSyncDownloading = Hash;
					m_CloudSyncUploadPath = m_vCloudLocalUploads.front().m_Path;
					m_CloudSyncUploading = true;
					const unsigned Sessions = m_vCloudLocalUploads.front().m_MapSessions;
					Start("?map_sessions=" + std::to_string(Sessions), vData.data(), vData.size());
				}
			}
			else
				m_vCloudLocalUploads.erase(m_vCloudLocalUploads.begin());
		}
		m_pCloudReadJob.reset();
		if(m_pCloudSyncRequest)
			return;
	}
	if(!m_pCloudReadJob && !m_vCloudLocalUploads.empty())
	{
		m_pCloudReadJob = std::make_shared<CGhostCloudReadJob>(Storage(), m_vCloudLocalUploads.front().m_Path);
		Engine()->AddJob(m_pCloudReadJob);
	}
}

static const LOG_COLOR LOG_COLOR_GHOST{165, 153, 153};

void CGhost::SetGhostSkinData(CGhostSkin *pSkin, const char *pSkinName, int UseCustomColor, int ColorBody, int ColorFeet)
{
	StrToInts(pSkin->m_aSkin, std::size(pSkin->m_aSkin), pSkinName);
	pSkin->m_UseCustomColor = UseCustomColor;
	pSkin->m_ColorBody = ColorBody;
	pSkin->m_ColorFeet = ColorFeet;
}

void CGhost::GetGhostCharacter(CGhostCharacter *pGhostChar, const CNetObj_Character *pChar, const CNetObj_DDNetCharacter *pDDnetChar)
{
	pGhostChar->m_X = pChar->m_X;
	pGhostChar->m_Y = pChar->m_Y;
	pGhostChar->m_VelX = pChar->m_VelX;
	pGhostChar->m_VelY = 0;
	pGhostChar->m_Angle = pChar->m_Angle;
	pGhostChar->m_Direction = pChar->m_Direction;
	int Weapon = pChar->m_Weapon;
	if(pDDnetChar != nullptr && pDDnetChar->m_FreezeEnd != 0)
	{
		Weapon = WEAPON_NINJA;
	}
	pGhostChar->m_Weapon = Weapon;
	pGhostChar->m_HookState = pChar->m_HookState;
	pGhostChar->m_HookX = pChar->m_HookX;
	pGhostChar->m_HookY = pChar->m_HookY;
	pGhostChar->m_AttackTick = pChar->m_AttackTick;
	pGhostChar->m_Tick = pChar->m_Tick;
}

void CGhost::GetNetObjCharacter(CNetObj_Character *pChar, const CGhostCharacter *pGhostChar)
{
	mem_zero(pChar, sizeof(CNetObj_Character));
	pChar->m_X = pGhostChar->m_X;
	pChar->m_Y = pGhostChar->m_Y;
	pChar->m_VelX = pGhostChar->m_VelX;
	pChar->m_VelY = 0;
	pChar->m_Angle = pGhostChar->m_Angle;
	pChar->m_Direction = pGhostChar->m_Direction;
	pChar->m_Weapon = pGhostChar->m_Weapon;
	pChar->m_HookState = pGhostChar->m_HookState;
	pChar->m_HookX = pGhostChar->m_HookX;
	pChar->m_HookY = pGhostChar->m_HookY;
	pChar->m_AttackTick = pGhostChar->m_AttackTick;
	pChar->m_HookedPlayer = -1;
	pChar->m_Tick = pGhostChar->m_Tick;
}

CGhost::CGhostPath::CGhostPath(CGhostPath &&Other) noexcept :
	m_ChunkSize(Other.m_ChunkSize), m_NumItems(Other.m_NumItems), m_vpChunks(std::move(Other.m_vpChunks))
{
	Other.m_NumItems = 0;
	Other.m_vpChunks.clear();
}

CGhost::CGhostPath &CGhost::CGhostPath::operator=(CGhostPath &&Other) noexcept
{
	Reset(Other.m_ChunkSize);
	m_NumItems = Other.m_NumItems;
	m_vpChunks = std::move(Other.m_vpChunks);
	Other.m_NumItems = 0;
	Other.m_vpChunks.clear();
	return *this;
}

void CGhost::CGhostPath::Reset(int ChunkSize)
{
	for(auto &pChunk : m_vpChunks)
		free(pChunk);
	m_vpChunks.clear();
	m_ChunkSize = ChunkSize;
	m_NumItems = 0;
}

void CGhost::CGhostPath::SetSize(int Items)
{
	int Chunks = m_vpChunks.size();
	int NeededChunks = (Items + m_ChunkSize - 1) / m_ChunkSize;

	if(NeededChunks > Chunks)
	{
		m_vpChunks.resize(NeededChunks);
		for(int i = Chunks; i < NeededChunks; i++)
			m_vpChunks[i] = (CGhostCharacter *)calloc(m_ChunkSize, sizeof(CGhostCharacter));
	}

	m_NumItems = Items;
}

void CGhost::CGhostPath::Add(const CGhostCharacter &Char)
{
	SetSize(m_NumItems + 1);
	*Get(m_NumItems - 1) = Char;
}

CGhostCharacter *CGhost::CGhostPath::Get(int Index)
{
	if(Index < 0 || Index >= m_NumItems)
		return nullptr;

	int Chunk = Index / m_ChunkSize;
	int Pos = Index % m_ChunkSize;
	return &m_vpChunks[Chunk][Pos];
}

void CGhost::GetPath(char *pBuf, int Size, const char *pPlayerName, int Time) const
{
	const char *pMap = GameClient()->Map()->BaseName();
	SHA256_DIGEST Sha256 = GameClient()->Map()->Sha256();
	char aSha256[SHA256_MAXSTRSIZE];
	sha256_str(Sha256, aSha256, sizeof(aSha256));

	char aPlayerName[MAX_NAME_LENGTH];
	str_copy(aPlayerName, pPlayerName);
	str_sanitize_filename(aPlayerName);

	char aTimestamp[32];
	str_timestamp_format(aTimestamp, sizeof(aTimestamp), TimestampFormat::NOSPACE);

	if(Time < 0)
		str_format(pBuf, Size, "%s/%s_%s_%s_tmp_%d.gho", ms_pGhostDir, pMap, aPlayerName, aSha256, process_id());
	else
		str_format(pBuf, Size, "%s/%s_%s_%d.%03d_%s_%s.gho", ms_pGhostDir, pMap, aPlayerName, Time / 1000, Time % 1000, aTimestamp, aSha256);
}

void CGhost::AddInfos(const CNetObj_Character *pChar, const CNetObj_DDNetCharacter *pDDnetChar)
{
	int NumTicks = m_CurGhost.m_Path.Size();

	// do not start writing to file as long as we still touch the start line
	if(g_Config.m_ClRaceSaveGhost && !GhostRecorder()->IsRecording() && NumTicks > 0)
	{
		GetPath(m_aTmpFilename, sizeof(m_aTmpFilename), m_CurGhost.m_aPlayer);
		GhostRecorder()->Start(m_aTmpFilename, GameClient()->Map()->BaseName(), GameClient()->Map()->Sha256(), m_CurGhost.m_aPlayer);

		GhostRecorder()->WriteData(GHOSTDATA_TYPE_START_TICK, &m_CurGhost.m_StartTick, sizeof(int));
		GhostRecorder()->WriteData(GHOSTDATA_TYPE_SKIN, &m_CurGhost.m_Skin, sizeof(CGhostSkin));
		for(int i = 0; i < NumTicks; i++)
			GhostRecorder()->WriteData(GHOSTDATA_TYPE_CHARACTER, m_CurGhost.m_Path.Get(i), sizeof(CGhostCharacter));
	}

	CGhostCharacter GhostChar;
	GetGhostCharacter(&GhostChar, pChar, pDDnetChar);
	m_CurGhost.m_Path.Add(GhostChar);
	if(GhostRecorder()->IsRecording())
		GhostRecorder()->WriteData(GHOSTDATA_TYPE_CHARACTER, &GhostChar, sizeof(CGhostCharacter));
}

int CGhost::GetSlot() const
{
	for(int i = 0; i < MAX_ACTIVE_GHOSTS; i++)
		if(m_aActiveGhosts[i].Empty())
			return i;
	return -1;
}

int CGhost::FreeSlots() const
{
	int Num = 0;
	for(const auto &ActiveGhost : m_aActiveGhosts)
		if(ActiveGhost.Empty())
			Num++;
	return Num;
}

void CGhost::CheckStart()
{
	int RaceTick = -GameClient()->m_Snap.m_pGameInfoObj->m_WarmupTimer;
	int RenderTick = m_NewRenderTick;

	if(GameClient()->LastRaceTick() != RaceTick && Client()->GameTick(g_Config.m_ClDummy) - RaceTick < Client()->GameTickSpeed())
	{
		if(m_Rendering && m_RenderingStartedByServer) // race restarted: stop rendering
			StopRender();
		if(m_Recording && GameClient()->LastRaceTick() != -1) // race restarted: activate restarting for local start detection so we have a smooth transition
			m_AllowRestart = true;
		if(GameClient()->LastRaceTick() == -1) // no restart: reset rendering preparations
			m_NewRenderTick = -1;
		if(GhostRecorder()->IsRecording()) // race restarted: stop recording
			GhostRecorder()->Stop(0, -1);
		int StartTick = RaceTick;

		if(GameClient()->m_GameInfo.m_BugDDRaceGhost) // the client recognizes the start one tick earlier than ddrace servers
			StartTick--;
		StartRecord(StartTick);
		RenderTick = StartTick;
	}

	TryRenderStart(RenderTick, true);
}

void CGhost::CheckStartLocal(bool Predicted)
{
	if(Predicted) // rendering
	{
		int RenderTick = m_NewRenderTick;

		vec2 PrevPos = GameClient()->m_PredictedPrevChar.m_Pos;
		vec2 Pos = GameClient()->m_PredictedChar.m_Pos;
		if(((!m_Rendering && RenderTick == -1) || m_AllowRestart) && GameClient()->RaceHelper()->IsStart(PrevPos, Pos))
		{
			if(m_Rendering && !m_RenderingStartedByServer) // race restarted: stop rendering
				StopRender();
			RenderTick = Client()->PredGameTick(g_Config.m_ClDummy);
		}

		TryRenderStart(RenderTick, false);
	}
	else // recording
	{
		int PrevTick = GameClient()->m_Snap.m_pLocalPrevCharacter->m_Tick;
		int CurTick = GameClient()->m_Snap.m_pLocalCharacter->m_Tick;
		vec2 PrevPos = vec2(GameClient()->m_Snap.m_pLocalPrevCharacter->m_X, GameClient()->m_Snap.m_pLocalPrevCharacter->m_Y);
		vec2 Pos = vec2(GameClient()->m_Snap.m_pLocalCharacter->m_X, GameClient()->m_Snap.m_pLocalCharacter->m_Y);

		// detecting death, needed because race allows immediate respawning
		if((!m_Recording || m_AllowRestart) && m_LastDeathTick < PrevTick)
		{
			// estimate the exact start tick
			int RecordTick = -1;
			int TickDiff = CurTick - PrevTick;
			for(int i = 0; i < TickDiff; i++)
			{
				if(GameClient()->RaceHelper()->IsStart(mix(PrevPos, Pos, (float)i / TickDiff), mix(PrevPos, Pos, (float)(i + 1) / TickDiff)))
				{
					RecordTick = PrevTick + i + 1;
					if(!m_AllowRestart)
						break;
				}
			}
			if(RecordTick != -1)
			{
				if(GhostRecorder()->IsRecording()) // race restarted: stop recording
					GhostRecorder()->Stop(0, -1);
				StartRecord(RecordTick);
			}
		}
	}
}

void CGhost::TryRenderStart(int Tick, bool ServerControl)
{
	// only restart rendering if it did not change since last tick to prevent stuttering
	if(m_NewRenderTick != -1 && m_NewRenderTick == Tick)
	{
		StartRender(Tick);
		Tick = -1;
		m_RenderingStartedByServer = ServerControl;
	}
	m_NewRenderTick = Tick;
}

void CGhost::OnNewSnapshot()
{
	if(!GameClient()->m_GameInfo.m_Race || !g_Config.m_ClRaceGhost || Client()->State() != IClient::STATE_ONLINE)
		return;
	if(!GameClient()->m_Snap.m_pGameInfoObj || GameClient()->m_Snap.m_SpecInfo.m_Active || !GameClient()->m_Snap.m_pLocalCharacter || !GameClient()->m_Snap.m_pLocalPrevCharacter)
		return;

	const bool RaceFlag = GameClient()->m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_RACETIME;
	const bool ServerControl = RaceFlag && g_Config.m_ClRaceGhostServerControl;

	if(!ServerControl)
		CheckStartLocal(false);
	else
		CheckStart();

	if(m_Recording)
		AddInfos(GameClient()->m_Snap.m_pLocalCharacter, (GameClient()->m_Snap.m_LocalClientId != -1 && GameClient()->m_Snap.m_aCharacters[GameClient()->m_Snap.m_LocalClientId].m_HasExtendedData) ? &GameClient()->m_Snap.m_aCharacters[GameClient()->m_Snap.m_LocalClientId].m_ExtendedData : nullptr);
}

void CGhost::OnNewPredictedSnapshot()
{
	if(!GameClient()->m_GameInfo.m_Race || !g_Config.m_ClRaceGhost || Client()->State() != IClient::STATE_ONLINE)
		return;
	if(!GameClient()->m_Snap.m_pGameInfoObj || GameClient()->m_Snap.m_SpecInfo.m_Active || !GameClient()->m_Snap.m_pLocalCharacter || !GameClient()->m_Snap.m_pLocalPrevCharacter)
		return;

	const bool RaceFlag = GameClient()->m_Snap.m_pGameInfoObj->m_GameStateFlags & GAMESTATEFLAG_RACETIME;
	const bool ServerControl = RaceFlag && g_Config.m_ClRaceGhostServerControl;

	if(!ServerControl)
		CheckStartLocal(true);
}

void CGhost::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		return;

	// Play the ghost
	if(!m_Rendering || !g_Config.m_ClRaceShowGhost)
		return;

	int PlaybackTick = Client()->PredGameTick(g_Config.m_ClDummy) - m_StartRenderTick;

	CScreenRect ScreenRect = Graphics()->GetScreen();

	// 200x200 box around the player
	ScreenRect.Expand(100.0f);

	for(auto &Ghost : m_aActiveGhosts)
	{
		if(Ghost.Empty())
			continue;

		int GhostTick = Ghost.m_StartTick + PlaybackTick;
		while(Ghost.m_PlaybackPos >= 0 && Ghost.m_Path.Get(Ghost.m_PlaybackPos)->m_Tick < GhostTick)
		{
			if(Ghost.m_PlaybackPos < Ghost.m_Path.Size() - 1)
				Ghost.m_PlaybackPos++;
			else
				Ghost.m_PlaybackPos = -1;
		}

		if(Ghost.m_PlaybackPos < 0)
			continue;

		int CurPos = Ghost.m_PlaybackPos;
		int PrevPos = std::max(0, CurPos - 1);
		if(Ghost.m_Path.Get(PrevPos)->m_Tick > GhostTick)
			continue;

		CNetObj_Character Player, Prev;
		GetNetObjCharacter(&Player, Ghost.m_Path.Get(CurPos));
		GetNetObjCharacter(&Prev, Ghost.m_Path.Get(PrevPos));

		int TickDiff = Player.m_Tick - Prev.m_Tick;
		float IntraTick = 0.f;
		if(TickDiff > 0)
			IntraTick = (GhostTick - Prev.m_Tick - 1 + Client()->PredIntraGameTick(g_Config.m_ClDummy)) / TickDiff;

		Player.m_AttackTick += Client()->GameTick(g_Config.m_ClDummy) - GhostTick;

		const CTeeRenderInfo *pRenderInfo = &Ghost.m_pManagedTeeRenderInfo->TeeRenderInfo();
		CTeeRenderInfo GhostNinjaRenderInfo;
		if(Player.m_Weapon == WEAPON_NINJA && g_Config.m_ClShowNinja)
		{
			// change the skin for the ghost to the ninja
			GhostNinjaRenderInfo = Ghost.m_pManagedTeeRenderInfo->TeeRenderInfo();
			GhostNinjaRenderInfo.ApplySkin(GameClient()->m_Players.NinjaTeeRenderInfo()->TeeRenderInfo());
			GhostNinjaRenderInfo.m_CustomColoredSkin = GameClient()->IsTeamPlay();
			if(!GhostNinjaRenderInfo.m_CustomColoredSkin)
			{
				GhostNinjaRenderInfo.m_ColorBody = ColorRGBA(1, 1, 1);
				GhostNinjaRenderInfo.m_ColorFeet = ColorRGBA(1, 1, 1);
			}
			pRenderInfo = &GhostNinjaRenderInfo;
		}

		GameClient()->m_Players.RenderHook(ScreenRect, &Prev, &Player, pRenderInfo, -2, IntraTick);
		GameClient()->m_Players.RenderPlayer(ScreenRect, &Prev, &Player, pRenderInfo, -2, IntraTick);
	}
}

void CGhost::OnUpdate()
{
	if(Client()->State() != IClient::STATE_DEMOPLAYBACK)
		UpdateCloudSync();
}

void CGhost::UpdateTeeRenderInfo(CGhostItem &Ghost)
{
	CSkinDescriptor SkinDescriptor;
	SkinDescriptor.m_Flags = CSkinDescriptor::FLAG_SIX;
	IntsToStr(Ghost.m_Skin.m_aSkin, std::size(Ghost.m_Skin.m_aSkin), SkinDescriptor.m_aSkinName, std::size(SkinDescriptor.m_aSkinName));
	if(!CSkin::IsValidName(SkinDescriptor.m_aSkinName))
	{
		str_copy(SkinDescriptor.m_aSkinName, "default");
	}

	CTeeRenderInfo TeeRenderInfo;
	TeeRenderInfo.ApplyColors(Ghost.m_Skin.m_UseCustomColor, Ghost.m_Skin.m_ColorBody, Ghost.m_Skin.m_ColorFeet);
	TeeRenderInfo.m_Size = 64.0f;

	Ghost.m_pManagedTeeRenderInfo = GameClient()->CreateManagedTeeRenderInfo(TeeRenderInfo, SkinDescriptor);
}

void CGhost::StartRecord(int Tick)
{
	m_Recording = true;
	m_CurGhost.Reset();
	m_CurGhost.m_StartTick = Tick;

	const CGameClient::CClientData *pData = &GameClient()->m_aClients[GameClient()->m_Snap.m_LocalClientId];
	str_copy(m_CurGhost.m_aPlayer, Client()->PlayerName());
	SetGhostSkinData(&m_CurGhost.m_Skin, pData->m_aSkinName, pData->m_UseCustomColor, pData->m_ColorBody, pData->m_ColorFeet);
	UpdateTeeRenderInfo(m_CurGhost);
}

void CGhost::StopRecord(int Time)
{
	m_Recording = false;
	bool RecordingToFile = GhostRecorder()->IsRecording();

	CMenus::CGhostItem *pOwnGhost = GameClient()->m_Menus.GetOwnGhost();
	const bool StoreGhost = Time > 0 && (!pOwnGhost || Time < pOwnGhost->m_Time || !g_Config.m_ClRaceGhostSaveBest);

	if(RecordingToFile)
		GhostRecorder()->Stop(m_CurGhost.m_Path.Size(), StoreGhost ? Time : -1);

	if(StoreGhost)
	{
		const int NumTicks = m_CurGhost.m_Path.Size();
		// add to active ghosts
		int Slot = GetSlot();
		if(Slot != -1 && (!pOwnGhost || Time < pOwnGhost->m_Time))
			m_aActiveGhosts[Slot] = std::move(m_CurGhost);

		if(pOwnGhost && pOwnGhost->Active() && Time < pOwnGhost->m_Time)
			Unload(pOwnGhost->m_Slot);

		// create ghost item
		CMenus::CGhostItem Item;
		if(RecordingToFile)
			GetPath(Item.m_aFilename, sizeof(Item.m_aFilename), m_CurGhost.m_aPlayer, Time);
		str_copy(Item.m_aPlayer, m_CurGhost.m_aPlayer);
		Item.m_Time = Time;
		Item.m_NumTicks = NumTicks;
		Item.m_Slot = Slot;

		// save new ghost file
		if(Item.HasFile())
			Storage()->RenameFile(m_aTmpFilename, Item.m_aFilename, IStorage::TYPE_SAVE);

		// add item to menu list
		GameClient()->m_Menus.UpdateOwnGhost(Item);
	}

	m_aTmpFilename[0] = '\0';
	m_CurGhost.Reset();
}

void CGhost::StartRender(int Tick)
{
	m_Rendering = true;
	m_StartRenderTick = Tick;
	for(auto &Ghost : m_aActiveGhosts)
		Ghost.m_PlaybackPos = 0;
}

void CGhost::StopRender()
{
	m_Rendering = false;
	m_NewRenderTick = -1;
}

int CGhost::Load(const char *pFilename)
{
	int Slot = GetSlot();
	if(Slot == -1)
		return -1;

	if(!GhostLoader()->Load(pFilename, GameClient()->Map()->BaseName(), GameClient()->Map()->Sha256(), GameClient()->Map()->Crc()))
		return -1;

	const CGhostInfo *pInfo = GhostLoader()->GetInfo();

	// select ghost
	CGhostItem *pGhost = &m_aActiveGhosts[Slot];
	pGhost->Reset();
	pGhost->m_Path.SetSize(pInfo->m_NumTicks);

	str_copy(pGhost->m_aPlayer, pInfo->m_aOwner);

	int Index = 0;
	bool FoundSkin = false;
	bool FoundCharacterNoTick = false;
	bool FoundCharacterTick = false;
	bool Error = false;

	int Type;
	while(GhostLoader()->ReadNextType(&Type))
	{
		if(Index == pInfo->m_NumTicks && (Type == GHOSTDATA_TYPE_CHARACTER || Type == GHOSTDATA_TYPE_CHARACTER_NO_TICK))
		{
			log_error_color(LOG_COLOR_GHOST, "ghost", "Failed to read ghost data: too many ghost characters");
			Error = true;
			break;
		}

		if(Type == GHOSTDATA_TYPE_SKIN && !FoundSkin)
		{
			if(!GhostLoader()->ReadData(Type, &pGhost->m_Skin, sizeof(CGhostSkin)))
			{
				log_error_color(LOG_COLOR_GHOST, "ghost", "Failed to read ghost data: failed to read skin");
				Error = true;
				break;
			}
			FoundSkin = true;
		}
		else if(Type == GHOSTDATA_TYPE_CHARACTER_NO_TICK)
		{
			if(FoundCharacterTick)
			{
				log_error_color(LOG_COLOR_GHOST, "ghost", "Failed to read ghost data: ghost character with and without tick cannot be mixed");
				Error = true;
				break;
			}
			else if(!GhostLoader()->ReadData(Type, pGhost->m_Path.Get(Index++), sizeof(CGhostCharacter_NoTick)))
			{
				log_error_color(LOG_COLOR_GHOST, "ghost", "Failed to read ghost data: failed to read ghost character (without tick)");
				Error = true;
				break;
			}
			FoundCharacterNoTick = true;
		}
		else if(Type == GHOSTDATA_TYPE_CHARACTER)
		{
			if(FoundCharacterNoTick)
			{
				log_error_color(LOG_COLOR_GHOST, "ghost", "Failed to read ghost data: ghost character with and without tick cannot be mixed");
				Error = true;
				break;
			}
			else if(!GhostLoader()->ReadData(Type, pGhost->m_Path.Get(Index++), sizeof(CGhostCharacter)))
			{
				log_error_color(LOG_COLOR_GHOST, "ghost", "Failed to read ghost data: failed to read ghost character (with tick)");
				Error = true;
				break;
			}
			FoundCharacterTick = true;
		}
		else if(Type == GHOSTDATA_TYPE_START_TICK)
		{
			if(!GhostLoader()->ReadData(Type, &pGhost->m_StartTick, sizeof(int)))
			{
				log_error_color(LOG_COLOR_GHOST, "ghost", "Failed to read ghost data: failed to read start tick");
				Error = true;
				break;
			}
		}
	}

	GhostLoader()->Close();

	if(!Error && Index != pInfo->m_NumTicks)
	{
		log_error_color(LOG_COLOR_GHOST, "ghost", "Failed to read all ghost data (got '%d' ticks, wanted '%d' ticks)", Index, pInfo->m_NumTicks);
		Error = true;
	}

	if(Error)
	{
		pGhost->Reset();
		return -1;
	}

	if(FoundCharacterNoTick)
	{
		int StartTick = 0;
		for(int i = 1; i < pInfo->m_NumTicks; i++) // estimate start tick
			if(pGhost->m_Path.Get(i)->m_AttackTick != pGhost->m_Path.Get(i - 1)->m_AttackTick)
				StartTick = pGhost->m_Path.Get(i)->m_AttackTick - i;
		for(int i = 0; i < pInfo->m_NumTicks; i++)
			pGhost->m_Path.Get(i)->m_Tick = StartTick + i;
	}

	if(pGhost->m_StartTick == -1)
		pGhost->m_StartTick = pGhost->m_Path.Get(0)->m_Tick;

	if(!FoundSkin)
	{
		SetGhostSkinData(&pGhost->m_Skin, "default", 0, 0, 0);
	}
	str_copy(pGhost->m_aFilename, pFilename);
	UpdateTeeRenderInfo(*pGhost);

	return Slot;
}

void CGhost::Unload(int Slot)
{
	m_aActiveGhosts[Slot].Reset();
}

void CGhost::UnloadAll()
{
	for(int i = 0; i < MAX_ACTIVE_GHOSTS; i++)
		Unload(i);
}

int CGhost::FindSlot(const char *pFilename) const
{
	for(int Slot = 0; Slot < MAX_ACTIVE_GHOSTS; ++Slot)
		if(!m_aActiveGhosts[Slot].Empty() && str_comp(m_aActiveGhosts[Slot].m_aFilename, pFilename) == 0)
			return Slot;
	return -1;
}

void CGhost::SaveGhost(CMenus::CGhostItem *pItem)
{
	int Slot = pItem->m_Slot;
	if(!pItem->Active() || pItem->HasFile() || m_aActiveGhosts[Slot].Empty() || GhostRecorder()->IsRecording())
		return;

	CGhostItem *pGhost = &m_aActiveGhosts[Slot];

	int NumTicks = pGhost->m_Path.Size();
	GetPath(pItem->m_aFilename, sizeof(pItem->m_aFilename), pItem->m_aPlayer, pItem->m_Time);
	GhostRecorder()->Start(pItem->m_aFilename, GameClient()->Map()->BaseName(), GameClient()->Map()->Sha256(), pItem->m_aPlayer);

	GhostRecorder()->WriteData(GHOSTDATA_TYPE_START_TICK, &pGhost->m_StartTick, sizeof(int));
	GhostRecorder()->WriteData(GHOSTDATA_TYPE_SKIN, &pGhost->m_Skin, sizeof(CGhostSkin));
	for(int i = 0; i < NumTicks; i++)
		GhostRecorder()->WriteData(GHOSTDATA_TYPE_CHARACTER, pGhost->m_Path.Get(i), sizeof(CGhostCharacter));

	GhostRecorder()->Stop(NumTicks, pItem->m_Time);
}

void CGhost::ConGPlay(IConsole::IResult *pResult, void *pUserData)
{
	CGhost *pGhost = (CGhost *)pUserData;
	pGhost->StartRender(pGhost->Client()->PredGameTick(g_Config.m_ClDummy));
}

void CGhost::OnConsoleInit()
{
	m_pGhostLoader = Kernel()->RequestInterface<IGhostLoader>();
	m_pGhostRecorder = Kernel()->RequestInterface<IGhostRecorder>();

	Console()->Register("gplay", "", CFGFLAG_CLIENT, ConGPlay, this, "Start playback of ghosts");
}

void CGhost::OnMessage(int MsgType, void *pRawMsg)
{
	// check for messages from server
	if(MsgType == NETMSGTYPE_SV_KILLMSG)
	{
		CNetMsg_Sv_KillMsg *pMsg = (CNetMsg_Sv_KillMsg *)pRawMsg;
		if(pMsg->m_Victim == GameClient()->m_Snap.m_LocalClientId)
		{
			if(m_Recording)
				StopRecord();
			StopRender();
			m_LastDeathTick = Client()->GameTick(g_Config.m_ClDummy);
		}
	}
	else if(MsgType == NETMSGTYPE_SV_KILLMSGTEAM)
	{
		CNetMsg_Sv_KillMsgTeam *pMsg = (CNetMsg_Sv_KillMsgTeam *)pRawMsg;
		for(int i = 0; i < MAX_CLIENTS; i++)
		{
			if(GameClient()->m_Teams.Team(i) == pMsg->m_Team && i == GameClient()->m_Snap.m_LocalClientId)
			{
				if(m_Recording)
					StopRecord();
				StopRender();
				m_LastDeathTick = Client()->GameTick(g_Config.m_ClDummy);
			}
		}
	}
	else if(MsgType == NETMSGTYPE_SV_CHAT)
	{
		CNetMsg_Sv_Chat *pMsg = (CNetMsg_Sv_Chat *)pRawMsg;
		if(pMsg->m_ClientId == -1 && m_Recording)
		{
			char aName[MAX_NAME_LENGTH];
			int Time = CRaceHelper::TimeFromFinishMessage(pMsg->m_pMessage, aName, sizeof(aName));
			if(Time > 0 && GameClient()->m_Snap.m_LocalClientId >= 0 && str_comp(aName, GameClient()->m_aClients[GameClient()->m_Snap.m_LocalClientId].m_aName) == 0)
			{
				if(m_Recording)
					StopRecord(Time);
				StopRender();
			}
		}
	}
	else if(MsgType == NETMSGTYPE_SV_RACEFINISH)
	{
		CNetMsg_Sv_RaceFinish *pMsg = (CNetMsg_Sv_RaceFinish *)pRawMsg;
		if(m_Recording && pMsg->m_ClientId == GameClient()->m_Snap.m_LocalClientId)
		{
			if(m_Recording)
				StopRecord(pMsg->m_Time);
			StopRender();
		}
	}
}

void CGhost::OnReset()
{
	StopRecord();
	StopRender();
	m_LastDeathTick = -1;
}

void CGhost::OnShutdown()
{
	if(m_pCloudSyncRequest)
		m_pCloudSyncRequest->Abort();
	m_pCloudSyncRequest.reset();
	if(m_pCloudScanJob)
		m_pCloudScanJob->Abort();
	if(m_pCloudReadJob)
		m_pCloudReadJob->Abort();
	m_pCloudScanJob.reset();
	m_pCloudReadJob.reset();
	OnReset();
}

void CGhost::OnMapLoad()
{
	OnReset();
	UnloadAll();
	if(GameClient()->Map()->IsLoaded())
	{
		LoadMapSessions();
		char aMapHash[SHA256_MAXSTRSIZE];
		sha256_str(GameClient()->Map()->Sha256(), aMapHash, sizeof(aMapHash));
		auto &Count = m_MapSessions[aMapHash];
		Count = std::min(Count + 1, 1'000'000u);
		SaveMapSessions();
	}
	GameClient()->m_Menus.GhostlistPopulate();
	m_CloudSyncChanged = false;
	m_AllowRestart = false;
}
