/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_CHAT_H
#define GAME_CLIENT_COMPONENTS_CHAT_H

#include <base/str.h>

#include <engine/console.h>
#include <engine/shared/config.h>
#include <engine/shared/protocol.h>
#include <engine/shared/ringbuffer.h>

#include <generated/protocol7.h>

#include <game/client/component.h>
#include <game/client/lineinput.h>
#include <game/client/render.h>
#include <game/client/ui.h>

#include <deque>
#include <unordered_map>
#include <vector>

class IHttpRequest;

constexpr auto SAVES_FILE = "ddnet-saves.txt";

class CChat : public CComponent
{
	static constexpr float CHAT_HEIGHT_FULL = 200.0f;
	static constexpr float CHAT_HEIGHT_MIN = 50.0f;
	static constexpr float CHAT_FONTSIZE_WIDTH_RATIO = 2.5f;


	CLineInputBuffered<MAX_CHAT_LENGTH> m_Input;
	struct SBubble
	{
		char m_aText[256]{};
		mutable std::string m_aLines[2];
		mutable float m_aWidths[2]{};
		mutable int m_LineCount = 0;
		mutable int m_LayoutLanguage = -1;
		uint64_t m_Sequence = 0;
		int64_t m_Start = 0;
	};
	SBubble m_aBubbles[MAX_CLIENTS];
	SBubble m_aOutgoingBubbles[MAX_CLIENTS];
	void DrawWorldBubble(const SBubble &Bubble, vec2 Position, float Alpha, float Progress);
	int64_t m_ExpandedSince = 0;
	class CLine
	{
	public:
		CLine();
		void Reset(CChat &This);

		bool m_Initialized;
		int64_t m_Time;
		float m_aYOffset[2];
		int m_ClientId;
		int m_TeamNumber;
		bool m_Team;
		bool m_Whisper;
		int m_NameColor;
		char m_aName[64];
		char m_aText[MAX_CHAT_LENGTH];
		char m_aOriginalText[MAX_CHAT_LENGTH];
		char m_aCachedTranslation[MAX_CHAT_LENGTH];
		uint64_t m_Sequence = 0;
		int m_GameTick = 0;
		char m_aGameChatHash[65]{};
		char m_aGameChatObservationId[37]{};
		int64_t m_GameChatObserveRetryAt = 0;
		bool m_GameChatEligible = false, m_GameChatObserved = false, m_GameChatResolved = false;
		bool m_GameChatLocalServer = false;
		uint64_t m_GameChatPendingReplyTargetSequence = 0;
		int64_t m_GameChatResolvedAt = 0;
		std::shared_ptr<IHttpRequest> m_pGameChatObserve, m_pGameChatResolve, m_pGameChatAction, m_pGameChatReply;
		int64_t m_GameChatActionRetryAt = 0;
		std::string m_GameChatActionEmoji;
		std::string m_GameChatOwnReaction;
		int64_t m_GameChatReplyRetryAt = 0;
		bool m_GameChatLocalReply = false;
		std::vector<std::pair<std::string, int>> m_vGameChatReactions;
		std::string m_GameChatQueuedReaction;
		float m_aGameChatHitWidth[2]{};
		int m_GameChatReplyClientId = -1;
		int64_t m_GameChatReplyTick = 0;
		std::string m_GameChatReplyName, m_GameChatReplyHash;
		std::string m_GameChatReplyQuote;
		int m_CachedTranslationLanguage = -1;
		bool m_TranslationAttempted = false;
		bool m_TranslationPending = false;
		bool m_Friend;
		bool m_Highlighted;
		bool m_Translated;
		std::optional<ColorRGBA> m_CustomColor;

		STextContainerIndex m_TextContainerIndex;
		int m_QuadContainerIndex;

		std::shared_ptr<CManagedTeeRenderInfo> m_pManagedTeeRenderInfo;

		float m_TextYOffset;
	};

	bool m_PrevScoreBoardShowed;
	bool m_PrevShowChat;

	std::deque<CLine> m_aLines;
	int m_ChatScroll = 0;
	std::vector<size_t> m_vPreparedLines;
	uint64_t m_NextLineSequence = 1;
	bool m_LastChatTranslationEnabled = false;
	int m_LastChatTranslationLanguage = -1;
	struct CTranslation
	{
		std::shared_ptr<IHttpRequest> m_pRequest;
		std::string m_CacheKey;
		int64_t m_Deadline = 0;
		int m_ClientId;
		std::string m_Name;
		std::string m_Original;
		std::string m_AddressedPrefix;
		int m_Language;
		int m_Team;
		uint64_t m_LineSequence = 0;
		std::vector<std::pair<std::string, std::string>> m_vNames;
	};
	std::deque<CTranslation> m_Translations;
	std::deque<CTranslation> m_OutgoingTranslations;
	std::string ProtectChatText(CTranslation &Translation, const char *pLine, int ClientId);
	bool RequestTranslation(std::deque<CTranslation> &Queue, const char *pLine, int ClientId, int Team, int Language, uint64_t LineSequence = 0);
	void AddLineWithTranslation(int ClientId, int Team, const char *pLine, bool TranslationHandled, bool Translated,
		const char *pOriginalLine, const char *pCachedTranslation, int CachedTranslationLanguage);
	void SyncChatTranslation();
	bool TranslationReady(const CTranslation &Translation) const;
	std::string TranslationResult(const CTranslation &Translation);
	std::unordered_map<std::string, std::string> m_TranslationCache;
	std::unordered_map<std::string, std::weak_ptr<IHttpRequest>> m_TranslationInFlight;
	void SendChatNow(int Team, const char *pLine);
	void ClearTranslations();
	void PollTranslations();

	enum
	{
		// client IDs for special messages
		CLIENT_MSG = -2,
		SERVER_MSG = -1,
	};

	enum
	{
		MODE_NONE = 0,
		MODE_ALL,
		MODE_TEAM,
	};

	enum
	{
		CHAT_SERVER = 0,
		CHAT_HIGHLIGHT,
		CHAT_CLIENT,
		CHAT_NUM,
	};

	int m_Mode;
	bool m_Show;
	bool m_CompletionUsed;
	int m_CompletionChosen;
	char m_aCompletionBuffer[MAX_CHAT_LENGTH];
	int m_PlaceholderOffset;
	int m_PlaceholderLength;
	static char ms_aDisplayText[MAX_CHAT_LENGTH];
	class CRateablePlayer
	{
	public:
		int m_ClientId;
		int m_Score;
	};
	CRateablePlayer m_aPlayerCompletionList[MAX_CLIENTS];
	int m_PlayerCompletionListLength;

	struct CCommand
	{
		char m_aName[IConsole::TEMPCMD_NAME_LENGTH];
		char m_aParams[IConsole::TEMPCMD_PARAMS_LENGTH];
		char m_aHelpText[IConsole::TEMPCMD_HELP_LENGTH];

		CCommand() = default;
		CCommand(const char *pName, const char *pParams, const char *pHelpText)
		{
			str_copy(m_aName, pName);
			str_copy(m_aParams, pParams);
			str_copy(m_aHelpText, pHelpText);
		}

		bool operator<(const CCommand &Other) const { return str_comp(m_aName, Other.m_aName) < 0; }
		bool operator<=(const CCommand &Other) const { return str_comp(m_aName, Other.m_aName) <= 0; }
		bool operator==(const CCommand &Other) const { return str_comp(m_aName, Other.m_aName) == 0; }
	};

	std::vector<CCommand> m_vServerCommands;
	bool m_ServerCommandsNeedSorting;

	struct CHistoryEntry
	{
		int m_Team;
		uint64_t m_GameChatReplyTargetSequence = 0;
		char m_aText[1];
	};
	CHistoryEntry *m_pHistoryEntry;
	CStaticRingBuffer<CHistoryEntry, 64 * 1024, CRingBufferBase::FLAG_RECYCLE> m_History;
	int m_PendingChatCounter;
	int64_t m_LastChatSend;
	int64_t m_aLastSoundPlayed[CHAT_NUM];
	bool m_IsInputCensored;
	char m_aCurrentInputText[MAX_CHAT_LENGTH];
	bool m_EditingNewLine;

	bool m_ServerSupportsCommandInfo;
	uint64_t m_GameChatReplySequence = 0;
	uint64_t m_GameChatAwaitingEchoTargetSequence = 0;
	int m_GameChatReplyClientId = -1;
	int64_t m_GameChatReplyTick = 0;
	std::string m_GameChatReplyName, m_GameChatReplyHash, m_GameChatReplyAddress, m_GameChatPendingLine;
	int64_t m_GameChatPendingReplyUntil = 0;
	int64_t m_GameChatNextResolveRequest = 0;
	bool m_GameChatContextPressed = false;

	static CUi::EPopupMenuFunctionResult PopupGameChatContext(void *pContext, CUIRect View, bool Active);
	void RequestGameChatObservation(CLine &Line);
	void PollGameChatLinks();
	void RequestGameChatAction(CLine &Line, const char *pEmoji);
	void SendGameChatReplyAnnotation(CLine &Line);

	static void ConSay(IConsole::IResult *pResult, void *pUserData);
	static void ConSayTeam(IConsole::IResult *pResult, void *pUserData);
	static void ConChat(IConsole::IResult *pResult, void *pUserData);
	static void ConShowChat(IConsole::IResult *pResult, void *pUserData);
	static void ConEcho(IConsole::IResult *pResult, void *pUserData);
	static void ConEchoConfig(IConsole::IResult *pResult, void *pUserData);
	static void ConClearChat(IConsole::IResult *pResult, void *pUserData);

	static void ConchainChatOld(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);
	static void ConchainChatFontSize(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);
	static void ConchainChatWidth(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData);

	bool LineShouldHighlight(const char *pLine, const char *pName);
	void StoreSave(const char *pText);

public:
	void RenderBubble(int ClientId, vec2 Position, float Alpha);
	float BubbleOpacity(int ClientId) const;
	CChat();
	int Sizeof() const override { return sizeof(*this); }

	static constexpr float MESSAGE_TEE_PADDING_RIGHT = 0.5f;

	bool IsActive() const { return m_Mode != MODE_NONE; }
	void AddLine(int ClientId, int Team, const char *pLine, bool TranslationHandled = false, bool Translated = false);
	static constexpr const char *CHAT_TRANSLATION_LANGUAGES[] = {"en", "ru", "uk", "de", "fr", "es", "pl", "pt", "tr", "zh"};
	void EnableMode(int Team);
	void OpenWhisper(const char *pName);
	void DisableMode();
	void RegisterCommand(const char *pName, const char *pParams, const char *pHelpText);
	void UnregisterCommand(const char *pName);
	void Echo(const char *pString);
	void EchoConfig(const char *pName);

	void OnWindowResize() override;
	void OnConsoleInit() override;
	void OnStateChange(int NewState, int OldState) override;
	void OnRender() override;
	void OnPrepareLines(float y);
	void Reset();
	void OnRelease() override;
	void OnMessage(int MsgType, void *pRawMsg) override;
	bool OnInput(const IInput::CEvent &Event) override;
	void OnInit() override;

	void RebuildChat();
	void ClearLines();

	void EnsureCoherentFontSize() const;
	void EnsureCoherentWidth() const;

	float FontSize() const { return g_Config.m_ClChatFontSize / 10.0f; }
	float MessagePaddingX() const { return FontSize() * (5 / 6.f); }
	float MessagePaddingY() const { return FontSize() * (1 / 6.f); }
	float MessageTeeSize() const { return FontSize() * (7 / 6.f); }
	float MessageRounding() const { return FontSize() * (1 / 2.f); }

	// ----- send functions -----

	// Sends a chat message to the server.
	//
	// @param Team MODE_ALL=0 MODE_TEAM=1
	// @param pLine the chat message
	void SendChat(int Team, const char *pLine);

	// Sends a chat message to the server.
	//
	// It uses a queue with a maximum of 3 entries
	// that ensures there is a minimum delay of one second
	// between sent messages.
	//
	// It uses team or public chat depending on m_Mode.
	void SendChatQueued(const char *pLine);
};
#endif
