#ifndef GAME_CLIENT_REIV_SYSTEM_CHAT_H
#define GAME_CLIENT_REIV_SYSTEM_CHAT_H

#include <array>
#include <string>
#include <string_view>
#include <utility>

namespace ReivSystemChat
{
	inline std::string Russian(std::string_view Line)
	{
		static constexpr std::pair<std::string_view, std::string_view> aMessages[] = {
			{"Active moderator mode enabled for you.", "Для вас включён режим активного модератора."},
			{"Active moderator mode disabled for you.", "Для вас выключен режим активного модератора."},
			{"Your team is too large to save", "В вашей команде слишком много игроков для сохранения."},
			{"Save-function is disabled on this server", "На этом сервере отключено сохранение."},
			{"Practice mode enabled for your team, happy practicing!", "Для вашей команды включён режим тренировки. Удачи!"},
			{"Team 0 mode enabled for your team. This will make your team behave like team 0.", "Для вашей команды включён режим команды 0."},
			{"Team mode can't be changed while racing", "Режим команды нельзя изменить во время заезда."},
			{"Can't enable team 0 mode with practice mode on.", "Нельзя включить режим команды 0 во время тренировки."},
			{"You will now see all tees on this server, no matter the distance", "Теперь видны все игроки на сервере независимо от расстояния."},
			{"You will no longer see all tees on this server", "Теперь отображаются только ближайшие игроки."},
			{"Rescue is not enabled on this server and you're not in a team with /practice turned on. Note that you can't earn a rank with practice enabled.", "Спасение отключено на сервере, а ваша команда не включила /practice. В режиме тренировки результат не попадёт в рейтинг."},
			{"Rescue mode changed to auto.", "Спасение переключено в автоматический режим."},
			{"Rescue mode changed to manual.", "Спасение переключено в ручной режим."},
			{"Available rescue modes: auto, manual", "Доступные режимы спасения: auto, manual."},
			{"Unknown argument. Check '/rescuemode list'", "Неизвестный аргумент. См. /rescuemode list."},
			{"There is nowhere to go back to.", "Возвращаться некуда."},
			{"You're not in a team with /practice turned on. Note that you can't earn a rank with practice enabled.", "Ваша команда не включила /practice. В режиме тренировки результат не попадёт в рейтинг."},
			{"No player with this name found.", "Игрок с таким именем не найден."},
			{"Can't recognize specified arguments. Usage: /tpxy x y, e.g. /tpxy 9 3.", "Неверные аргументы. Использование: /tpxy x y, например /tpxy 9 3."},
			{"Invalid X coordinate.", "Недопустимая координата X."},
			{"Invalid Y coordinate.", "Недопустимая координата Y."},
			{"You haven't previously teleported. Use /tp before using this command.", "Вы ещё не телепортировались. Сначала используйте /tp."},
			{"There is no teleporter with that index on the map.", "На карте нет телепорта с таким номером."},
			{"There is no checkpoint teleporter with that index on the map.", "На карте нет контрольного телепорта с таким номером."},
			{"Command is not available on solo servers", "Команда недоступна на одиночных серверах."},
			{"You died of old age", "Вы умерли от старости."},
			{"You can't hit others", "Вы не можете бить других игроков."},
			{"You can hit others", "Вы можете бить других игроков."},
			{"You can't collide with others", "Вы не сталкиваетесь с другими игроками."},
			{"You can collide with others", "Вы сталкиваетесь с другими игроками."},
			{"You can't hook others", "Вы не можете цеплять других игроков крюком."},
			{"You can hook others", "Вы можете цеплять других игроков крюком."},
			{"You have unlimited air jumps", "Теперь у вас неограниченные прыжки в воздухе."},
			{"You don't have unlimited air jumps", "Неограниченные прыжки в воздухе отключены."},
			{"You have a jetpack gun", "Вы получили пистолет с реактивной тягой."},
			{"You lost your jetpack gun", "Пистолет с реактивной тягой потерян."},
			{"Teleport gun enabled", "Телепортация пистолетом включена."},
			{"Teleport gun disabled", "Телепортация пистолетом выключена."},
			{"Teleport grenade enabled", "Телепортация гранатой включена."},
			{"Teleport grenade disabled", "Телепортация гранатой выключена."},
			{"Teleport laser enabled", "Телепортация лазером включена."},
			{"Teleport laser disabled", "Телепортация лазером выключена."},
			{"You can hammer hit others", "Вы можете бить других игроков молотом."},
			{"You can't hammer hit others", "Вы не можете бить других игроков молотом."},
			{"You can shoot others with shotgun", "Вы можете стрелять в других игроков из дробовика."},
			{"You can't shoot others with shotgun", "Вы не можете стрелять в других игроков из дробовика."},
			{"You can shoot others with grenade", "Вы можете стрелять в других игроков из гранатомёта."},
			{"You can't shoot others with grenade", "Вы не можете стрелять в других игроков из гранатомёта."},
			{"You can shoot others with laser", "Вы можете стрелять в других игроков лазером."},
			{"You can't shoot others with laser", "Вы не можете стрелять в других игроков лазером."},
			{"You can see other players. To disable this use DDNet client and type /showothers", "Другие игроки видны. Чтобы скрыть их, введите /showothers в клиенте DDNet."},
			{"Invalid option", "Недопустимый вариант."},
			{"Server does not allow voting to kick players", "Сервер не разрешает голосовать за исключение игроков."},
			{"Invalid client id to kick", "Недопустимый ID игрока для исключения."},
			{"You can't kick yourself", "Нельзя исключить самого себя."},
			{"You can't kick authorized players", "Нельзя исключать авторизованных игроков."},
			{"You can kick only your team member", "Исключить можно только участника своей команды."},
			{"Server does not allow voting to move players to spectators", "Сервер не разрешает голосовать за перевод игроков в наблюдатели."},
			{"Invalid client id to move to spectators", "Недопустимый ID игрока для перевода в наблюдатели."},
			{"You can't move yourself to spectators", "Нельзя перевести себя в наблюдатели голосованием."},
			{"You can't move authorized players to spectators", "Нельзя переводить авторизованных игроков в наблюдатели."},
			{"You can only move your team member to spectators", "Перевести в наблюдатели можно только участника своей команды."},
			{"Kill Protection enabled. If you really want to join the spectators, first type /kill", "Включена защита от самоубийства. Чтобы перейти в наблюдатели, сначала введите /kill."},
			{"Invalid spectator id used", "Недопустимый ID наблюдателя."},
			{"You are running a vote please try again after the vote is done!", "Вы уже запустили голосование. Дождитесь его окончания."},
			{"Kill Protection enabled. If you really want to kill, type /kill", "Включена защита от самоубийства. Если хотите умереть, введите /kill."},
			{"Players are not allowed to chat from VPNs at this time", "Сейчас чат недоступен игрокам, использующим VPN."},
			{"Invalid whisper", "Недопустимое личное сообщение."},
			{"This person has disabled receiving whispers", "У этого игрока отключён приём личных сообщений."},
			{"You do not have an ongoing conversation. Whisper to someone to start one", "У вас нет активной переписки. Отправьте кому-нибудь личное сообщение."},
			{"The player you were whispering to hasn't reconnected yet or left. Please wait or whisper to someone else", "Собеседник ещё не переподключился или ушёл. Подождите или напишите другому игроку."},
			{"You can only vote after logging in.", "Голосовать можно после входа в аккаунт."},
			{"You are not allowed to vote because we're currently checking for VPNs. Try again in ~30 seconds.", "Сервер проверяет подключение на VPN. Повторите попытку примерно через 30 секунд."},
			{"You are not allowed to vote because you appear to be using a VPN. Try connecting without a VPN or contacting an admin if you think this is a mistake.", "Голосование недоступно, потому что подключение похоже на VPN. Отключите VPN или обратитесь к администратору."},
			{"Wait for current vote to end before calling a new one.", "Дождитесь окончания текущего голосования."},
			{"You are now in a solo part", "Вы вошли в одиночную секцию."},
			{"You are now out of the solo part", "Вы вышли из одиночной секции."},
			{"please visit DDNet.org or say /info and make sure to read our /rules", "Посетите DDNet.org или введите /info. Ознакомьтесь с правилами через /rules."},
			{"You have to be in a team (from 1-127)", "Вы должны быть в команде с номером от 1 до 127."},
			{"Could not find your Team", "Не удалось найти вашу команду."},
			{"To save all players in your team have to be alive and not in '/spec'", "Для сохранения все участники команды должны быть живы и находиться вне /spec."},
			{"Your team has not started yet", "Ваша команда ещё не стартовала."},
			{"Team can't be saved while in team 0 mode", "Нельзя сохранить команду в режиме команды 0."},
			{"Team can't be saved while a dragger is active", "Нельзя сохранить команду, пока действует тянущий лазер."},
			{"Team save already in progress", "Сохранение команды уже выполняется."},
			{"Team save disabled for teams in practice mode", "Сохранение команды недоступно в режиме тренировки."},
			{"Team load already in progress", "Загрузка команды уже выполняется."},
			{"Team can't be loaded while racing", "Нельзя загрузить команду во время заезда."},
			{"Team can't be loaded while in team 0 mode", "Нельзя загрузить команду в режиме команды 0."},
			{"Team can't be loaded while practice is enabled", "Нельзя загрузить команду, пока включён режим тренировки."},
			{"Start holding the hook before loading the savegame to keep the hook", "Зажмите крюк перед загрузкой, чтобы сохранить зацеп."},
			{"Active moderator mode disabled because you are afk.", "Режим активного модератора выключен из-за отсутствия активности."},
			{"The force pause timer is now over, you can exit with /spec", "Принудительная пауза закончилась. Выйдите командой /spec."},
			{"Can't /spec that quickly.", "Нельзя так часто использовать /spec."},
			{"Vote passed", "Голосование принято."},
			{"Vote failed", "Голосование отклонено."},
			{"Vote aborted", "Голосование отменено."},
			{"No vote in progress", "Сейчас нет активного голосования."},
			{"No vote in progress.", "Сейчас нет активного голосования."},
			{"DDraceNetwork Mod. Version: {}", "DDraceNetwork. Версия: {}"},
			{"'{}' entered and joined the game", "'{}' вошёл в игру"},
			{"'{}' has left the game", "'{}' вышел из игры"},
			{"'{}' has left the game ({})", "'{}' вышел из игры ({})"},
			{"'{}' joined the spectators", "'{}' перешёл в наблюдатели"},
			{"'{}' called vote to change server option '{}' ({})", "'{}' предложил изменить настройку сервера «{}» ({})"},
			{"{} finished in {};", "{} прошёл карту за {};"},
			{"{} finished in {}", "{} прошёл карту за {}"},
			{"{} finished with a new record: {}", "{} установил новый рекорд: {}"},
			{"You joined team {}", "Вы вошли в команду {}"},
			{"{} joined team {}", "{} вошёл в команду {}"},
			{"You are in team {}", "Вы в команде {}"},
			{"You have been muted for {} seconds", "Чат отключён для вас на {} сек."},
			{"Please wait {} seconds before voting again", "Подождите {} сек. перед следующим голосованием"},
			{"Vote passed enforced by authorized player", "Авторизованный игрок принудительно принял голосование."},
			{"Vote failed enforced by authorized player", "Авторизованный игрок принудительно отклонил голосование."},
			{"Vote failed because of veto. Find an empty server instead", "Голосование отклонено из-за вето. Попробуйте найти пустой сервер."},
			{"Server kick/spec votes are no longer actively moderated.", "Голосования за исключение и перевод в наблюдатели больше не модерируются."},
			{"'{}' called vote to change server option '{}'", "'{}' предложил изменить настройку сервера «{}»"},
			{"'{}' entered and joined the {}", "'{}' вошёл в игру и присоединился к {}"},
			{"'{}' called for vote to kick '{}' ({})", "'{}' начал голосование за исключение '{}' ({})"},
			{"'{}' called for vote to move '{}' to spectators ({})", "'{}' предложил перевести '{}' в наблюдатели ({})"},
			{"Teams are locked on this server", "На этом сервере команды заблокированы."},
			{"Your team is locked", "Ваша команда закрыта."},
			{"Your team is unlocked", "Ваша команда открыта."},
		};
		for(const auto &[Source, Translation] : aMessages)
		{
			auto Pattern = Source;
			auto Remaining = Line;
			std::array<std::string_view, 4> aArguments;
			size_t Count = 0;
			size_t Hole;
			while((Hole = Pattern.find("{}")) != std::string_view::npos && Count < aArguments.size())
			{
				if(!Remaining.starts_with(Pattern.substr(0, Hole)))
					break;
				Remaining.remove_prefix(Hole);
				Pattern.remove_prefix(Hole + 2);
				const auto NextLiteral = Pattern.substr(0, Pattern.find("{}"));
				const auto End = NextLiteral.empty() ? Remaining.size() :
						 Pattern.find("{}") == std::string_view::npos && Remaining.ends_with(NextLiteral) ?
								       Remaining.size() - NextLiteral.size() :
								       Remaining.find(NextLiteral);
				if(End == std::string_view::npos || End == 0)
					break;
				aArguments[Count++] = Remaining.substr(0, End);
				Remaining.remove_prefix(End);
			}
			if(Pattern != Remaining || Pattern.find("{}") != std::string_view::npos)
				continue;
			std::string Output;
			auto Text = Translation;
			for(size_t i = 0; i < Count; ++i)
			{
				const auto Position = Text.find("{}");
				Output += Text.substr(0, Position);
				Output += aArguments[i];
				Text.remove_prefix(Position + 2);
			}
			return Output + std::string(Text);
		}
		return {};
	}
}

#endif
