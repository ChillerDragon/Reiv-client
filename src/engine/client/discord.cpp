// Обновление статуса игры в Discord.

#include <base/dbg.h>
#include <base/mem.h>
#include <base/net.h>
#include <base/secure.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/client.h>
#include <engine/discord.h>
#include <engine/shared/config.h>

#include <charconv>
#include <string_view>

#if defined(CONF_DISCORD)
#if defined(CONF_FAMILY_WINDOWS)
#define IStorage IDiscordWindowsStorage
#endif
#include <discord_game_sdk.h>
#if defined(CONF_FAMILY_WINDOWS)
#undef IStorage
#endif

typedef enum EDiscordResult(DISCORD_API *FDiscordCreate)(DiscordVersion, struct DiscordCreateParams *, struct IDiscordCore **);

#if defined(CONF_DISCORD_DYNAMIC)
#include <dlfcn.h>
static FDiscordCreate GetDiscordCreate()
{
	void *pSdk = dlopen("discord_game_sdk.so", RTLD_NOW);
	if(!pSdk)
	{
		return nullptr;
	}
	return (FDiscordCreate)dlsym(pSdk, "DiscordCreate");
}
#else
static FDiscordCreate GetDiscordCreate()
{
	return DiscordCreate;
}
#endif

class CDiscord : public IDiscord
{
	DiscordActivity m_Activity;
	bool m_UpdateActivity = false;
	bool m_Published = false;
	bool m_ActivityPending = false;
	bool m_Reconnect = false;
	int64_t m_LastActivityUpdate = 0;
	int64_t m_SessionStart = 0;

	IDiscordCore *m_pCore = nullptr;
	IDiscordActivityEvents m_ActivityEvents;
	IDiscordActivityManager *m_pActivityManager = nullptr;
	int64_t m_NextInit = 0;
	int m_LastInitError = DiscordResult_Ok;

public:
	bool Init(FDiscordCreate pfnDiscordCreate)
	{
		m_pCore = nullptr;
		mem_zero(&m_ActivityEvents, sizeof(m_ActivityEvents));

		m_ActivityEvents.on_activity_join = &CDiscord::OnActivityJoin;
		m_pActivityManager = nullptr;

		DiscordCreateParams Params;
		DiscordCreateParamsSetDefault(&Params);

		const std::string_view Application = g_Config.m_ClReivDiscordApplication[0] ? g_Config.m_ClReivDiscordApplication : "1577052819423371397";
		int64_t ApplicationId = 0;
		const auto Parsed = std::from_chars(Application.data(), Application.data() + Application.size(), ApplicationId);
		if(Parsed.ec != std::errc{} || Parsed.ptr != Application.data() + Application.size() || ApplicationId <= 0)
			return true;
		Params.client_id = ApplicationId;
		Params.flags = EDiscordCreateFlags::DiscordCreateFlags_NoRequireDiscord;
		Params.event_data = this;
		Params.activity_events = &m_ActivityEvents;

		int Error = pfnDiscordCreate(DISCORD_VERSION, &Params, &m_pCore);
		if(Error != DiscordResult_Ok)
		{
			if(Error != m_LastInitError)
				dbg_msg("discord", "error initializing discord instance, error=%d", Error);
			m_LastInitError = Error;
			return true;
		}

		m_LastInitError = DiscordResult_Ok;
		m_pActivityManager = m_pCore->get_activity_manager(m_pCore);

		// which application to launch when joining activity
		m_pActivityManager->register_command(m_pActivityManager, CONNECTLINK_DOUBLE_SLASH);
		dbg_msg("discord", "connected to Discord for application %lld", static_cast<long long>(ApplicationId));

		return false;
	}

	CDiscord()
	{
		m_SessionStart = time_timestamp();
		ClearGameInfo();
	}

	~CDiscord() override
	{
		if(m_pCore)
			m_pCore->destroy(m_pCore);
	}

	static void DISCORD_CALLBACK OnActivityUpdated(void *pData, EDiscordResult Result)
	{
		auto *pSelf = static_cast<CDiscord *>(pData);
		pSelf->m_ActivityPending = false;
		const bool WasPublished = pSelf->m_Published;
		pSelf->m_Published = Result == DiscordResult_Ok;
		if(Result == DiscordResult_Ok && !WasPublished)
			dbg_msg("discord", "Reiv activity accepted");
		else if(Result != DiscordResult_Ok)
		{
			dbg_msg("discord", "activity update failed, error=%d", Result);
			pSelf->m_Reconnect = Result == DiscordResult_InternalError ||
				Result == DiscordResult_NotRunning || Result == DiscordResult_ServiceUnavailable;
		}
	}

	void Update() override
	{
		const int64_t Now = time_get();
		const int64_t Second = time_freq();
		if(!m_pCore)
		{
			if(!g_Config.m_ClReivDiscordPresence || Now < m_NextInit)
				return;
			m_NextInit = Now + 5 * Second;
			FDiscordCreate pfnDiscordCreate = GetDiscordCreate();
			if(!pfnDiscordCreate || Init(pfnDiscordCreate))
				return;
		}

		const bool Enabled = g_Config.m_ClReivDiscordPresence != 0;
		const auto Result = m_pCore->run_callbacks(m_pCore);
		if(!Enabled || m_Reconnect || Result == DiscordResult_InternalError ||
			Result == DiscordResult_NotRunning || Result == DiscordResult_ServiceUnavailable ||
			(m_ActivityPending && Now - m_LastActivityUpdate >= 8 * Second))
		{
			if(!Enabled)
				m_pActivityManager->clear_activity(m_pActivityManager, nullptr, nullptr);
			m_pCore->destroy(m_pCore);
			m_pCore = nullptr;
			m_pActivityManager = nullptr;
			m_ActivityPending = false;
			m_Published = false;
			m_Reconnect = false;
			m_UpdateActivity = true;
			m_NextInit = Enabled ? Now + 2 * Second : Now;
			return;
		}

		const int64_t Elapsed = Now - m_LastActivityUpdate;
		if(!m_ActivityPending && (m_UpdateActivity || !m_Published || Elapsed >= 30 * Second) &&
			(m_LastActivityUpdate == 0 || Elapsed >= 5 * Second))
		{
			m_UpdateActivity = false;
			m_ActivityPending = true;
			m_LastActivityUpdate = Now;
			m_pActivityManager->update_activity(m_pActivityManager, &m_Activity, this, OnActivityUpdated);
		}
	}

	void ClearGameInfo() override
	{
		ResetActivity();
		m_UpdateActivity = true;
	}

	void ResetActivity()
	{
		mem_zero(&m_Activity, sizeof(DiscordActivity));

		str_copy(m_Activity.assets.large_image, "rise_icon");
		str_copy(m_Activity.assets.large_text, "Reiv Client");
		str_copy(m_Activity.name, "Reiv Client");
		m_Activity.type = DiscordActivityType_Playing;
		str_copy(m_Activity.details, "In the main menu");
		m_Activity.timestamps.start = m_SessionStart;
	}

	void SetGameInfo(const CServerInfo &ServerInfo, bool Registered) override
	{
		ResetActivity();
		m_Activity.instance = true;

		str_copy(m_Activity.details, ServerInfo.m_aName);
		str_copy(m_Activity.state, ServerInfo.m_aMap);
		m_Activity.party.size.current_size = ServerInfo.m_NumClients;
		m_Activity.party.size.max_size = ServerInfo.m_MaxClients;
		// private makes it so the game isn't public to join, but there's 'Ask to Join' button instead
		m_Activity.party.privacy = Registered ? DiscordActivityPartyPrivacy_Public : DiscordActivityPartyPrivacy_Private;

		if(!Registered)
		{
			// private parties have random id to not leak the server ip
			char aPartyId[sizeof(m_Activity.party.id)];
			secure_random_password(aPartyId, sizeof(aPartyId), 64);
			str_copy(m_Activity.party.id, aPartyId);
		}
		UpdateServerIp(ServerInfo);

		m_UpdateActivity = true;
	}

	void UpdateServerInfo(const CServerInfo &ServerInfo) override
	{
		if(!m_Activity.instance)
			return;

		UpdateServerIp(ServerInfo);

		str_copy(m_Activity.details, ServerInfo.m_aName);
		str_copy(m_Activity.state, ServerInfo.m_aMap);
		m_Activity.party.size.max_size = ServerInfo.m_MaxClients;
		m_UpdateActivity = true;
	}

	void UpdatePlayerCount(int Count) override
	{
		if(!m_Activity.instance)
			return;

		if(m_Activity.party.size.current_size == Count)
			return;

		m_Activity.party.size.current_size = Count;
		m_UpdateActivity = true;
	}

	void UpdateServerIp(const CServerInfo &ServerInfo)
	{
		if(!m_Activity.instance)
			return;

		// secret is only shared when player is joining the game, or when they are invited for private games
		if(str_length(ServerInfo.m_aAddress) < (int)sizeof(m_Activity.secrets.join))
		{
			str_copy(m_Activity.secrets.join, ServerInfo.m_aAddress);
		}
		else
		{
			char aAddr[NETADDR_MAXSTRSIZE];
			net_addr_str(&ServerInfo.m_aAddresses[0], aAddr, sizeof(aAddr), true);
			str_copy(m_Activity.secrets.join, aAddr);
		}

		if(m_Activity.party.privacy == DiscordActivityPartyPrivacy_Public)
		{
			// id is sha256, because it didn't work with the ':' character
			char aPartyId[SHA256_MAXSTRSIZE];
			SHA256_DIGEST PartyIdSha256 = sha256(m_Activity.secrets.join, str_length(m_Activity.secrets.join));
			sha256_str(PartyIdSha256, aPartyId, sizeof(aPartyId));
			str_copy(m_Activity.party.id, aPartyId);
		}
	}

	static void DISCORD_CALLBACK OnActivityJoin(void *pEventData, const char *pSecret)
	{
		CDiscord *pSelf = static_cast<CDiscord *>(pEventData);
		IClient *pClient = pSelf->Kernel()->RequestInterface<IClient>();
		pClient->Connect(pSecret);
	}
};

static IDiscord *CreateDiscordImpl()
{
	FDiscordCreate pfnDiscordCreate = GetDiscordCreate();
	if(!pfnDiscordCreate)
	{
		return nullptr;
	}
	CDiscord *pDiscord = new CDiscord();
	return pDiscord;
}
#else
static IDiscord *CreateDiscordImpl()
{
	return nullptr;
}
#endif

class CDiscordStub : public IDiscord
{
	void Update() override {}
	void ClearGameInfo() override {}
	void SetGameInfo(const CServerInfo &ServerInfo, bool Registered) override {}
	void UpdateServerInfo(const CServerInfo &ServerInfo) override {}
	void UpdatePlayerCount(int Count) override {}
};

IDiscord *CreateDiscord()
{
	IDiscord *pDiscord = CreateDiscordImpl();
	if(pDiscord)
	{
		return pDiscord;
	}
	return new CDiscordStub();
}
