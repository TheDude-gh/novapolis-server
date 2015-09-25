#include "luuk.h"
#include "luuk_db.h"
#include "luuk_goal.h"
#include "luuk_cb.h"
#include "luuk_chatcmd.h"
#include "luuk_msg.h"

#include <vector> //nobuildzone
#include <math.h> //atan
#include "bot/bot.h" //
#include "../thread/thread.h"
#include "../signs_base.h" //
#include "../train.h" //Train
#include "../vehiclelist.h" //
#include "../object_type.h" //HQ
#include "network_server.h" //
#include "../command_func.h" //DoCommand + etc

#include "../tilearea_type.h" //TileArea
#include "../company_type.h" //CompanyByte
#include "../console_func.h" //IConsolePrintF
#include "../genworld.h" //GENERATE_NEW_SEED
#include "../date_func.h" //_date
#include "../strings_func.h" //GetString
#include "../station_base.h" //FOR_ALL_STATIONS
#include "../cmd_helper.h" //Extract
#include "../company_func.h" //_current_company
#include "../rev.h" //revision
#include "../debug.h"

#include "../game/game.hpp" //Game::GetInstance()
//#include "../game/game_config.hpp"
//#include "../game/game_info.hpp"
#include "../game/game_instance.hpp" //Game::isDead()

#include <time.h>
#include <sstream>
#include <iostream>
#include <stdio.h>

//IRC
Bot bot = Bot("BotNot");
class ThreadObject *_irc_thread = NULL;
std::string _irc_name = "";

//globals
struct Nobuildzone {
	OrthogonalTileArea area;
	CompanyByte owner;
};

std::vector<Nobuildzone> _no_build_zone;

bool _adminonly = false; //only admin rights, suppress other

char _winner_name[NETWORK_COMPANY_NAME_LENGTH] = "N";

int _game_end = -1;
int _game_runs = 0; //game runs from last launch
Day _frame_day = 99;

RestartTypes _restart = RESTART;
int _starts_paused = 0; //determine launch time when paused by GS, stages: 0=start,1=paused by GS,2=unpaused
bool _next_game_msg;//next game start at/game ends at
time_t _start_time = 0; //timetable start unix timestamp
time_t _end_time = 0; //timetable end unix timestamp
time_t _restart_time = 0; //real restart time when game ends
uint _game_id = 0;//db actual game id

bool _five_minutes_before_start_msg = false;
bool _one_minute_before_start_msg = false;
bool _ten_seconds_before_start_msg = false;

uint32 _max_town_size = 0;
Money _target_goal = 1;

uint _max_comp = 15;

bool _citybuilder = false; //city builder style game

ChatCommand ChatCmdList;
//declaration of functions
bool CV_AllowSellVehicle(TileIndex tile, uint32 p1);
void CV_SetCompanyOwner(CompanyID c_index, uint16 player_id);
void CV_UpdateTrainCount();
static void BotThread(void *bot);

void CV_UnpauseGame();

void CV_Restart();
bool CV_UnpauseServer();

void CV_CargoMsg(CargoID cargo, int from_id, int companyID);

void CV_Login(int from_id, char * name, char * pass, bool from_register = false);
void CV_SetPlayerID(NetworkClientInfo *ci, int temp_id);
bool CV_IsValidClientName(int from_id, const char * name);
void CV_PrintGameInfoTimes(int from_id);
void CV_Check_MiniGoals();
void CV_MiniGoals(int id, int cid = INVALID_CLIENT_ID);  //must be logged(player_id!=0)
void CV_MiniGoalCheck();

void CV_PrintTimeLeft(int from_id);
void CV_UpdateCompanyClientCount();
void CV_Clients(int from_id);
void CV_BanIP(const char * banip, int days, const char * by, const char * why, ClientID admod);
void CV_Reset(int from_id, int companyid, bool resetme = false);
bool CV_IsValidIP(const char * ip, const char * last);

void CV_UpdateTownQuest();
void CV_UpdateStationCount();
void CV_UpdateMaxTownSize();
void CV_SyncCB(int from_id, bool admin = false);
//chatcommandfunc
void ChatCommandRegister();
//code
std::string CV_GetColour(byte colour){
	switch(colour){
		case COLOUR_DARK_BLUE: return "Dark Blue";
		case COLOUR_PALE_GREEN: return "Pale Green";
		case COLOUR_PINK: return "Pink";
		case COLOUR_YELLOW: return "Yellow";
		case COLOUR_RED: return "Red";
		case COLOUR_LIGHT_BLUE: return "Light Blue";
		case COLOUR_GREEN: return "Green";
		case COLOUR_DARK_GREEN: return "Dark Green";
		case COLOUR_BLUE: return "Blue";
		case COLOUR_CREAM: return "Cream";
		case COLOUR_MAUVE: return "Mauve";
		case COLOUR_PURPLE: return "Purple";
		case COLOUR_ORANGE: return "Orange";
		case COLOUR_BROWN: return "Brown";
		case COLOUR_GREY: return "Grey";
		case COLOUR_WHITE: return "White";
		default: return "SPECTATOR";
	}
}
std::string IRC_GetColour(byte company_colour){
	std::string irc_code = "";
	std::string irc_colour = "";

	switch(company_colour){
		case COLOUR_DARK_BLUE:	irc_code = "2Dark Blue"; break;
		case COLOUR_PALE_GREEN:	irc_code = "1,9Pale Green"; break; //twin
		case COLOUR_PINK:		irc_code = "13,1Pink"; break;
		case COLOUR_YELLOW:		irc_code = "8Yellow"; break;
		case COLOUR_RED:		irc_code = "4,1Red"; break;
		case COLOUR_LIGHT_BLUE:	irc_code = "11Light Blue"; break;
		case COLOUR_GREEN:		irc_code = "9Green"; break;
		case COLOUR_DARK_GREEN:	irc_code = "1,3Dark Green"; break;
		case COLOUR_BLUE:		irc_code = "12Blue"; break;
		case COLOUR_CREAM:		irc_code = "1,7Cream"; break; //twin
		case COLOUR_MAUVE:		irc_code = "10,1Mauve"; break;
		case COLOUR_PURPLE:		irc_code = "6Purple"; break;
		case COLOUR_ORANGE:		irc_code = "7,1Orange"; break;
		case COLOUR_BROWN:		irc_code = "5Brown"; break;
		case COLOUR_GREY:		irc_code = "14,1Grey"; break;
		case COLOUR_WHITE:		irc_code = "0White"; break;
		default: return ""; //1 = BLACK
	}
	irc_colour.append("\3" + irc_code + "\3");
	return irc_colour;
}

CV_Goal CV_IsGoalCommand(char * msg, int from_id, int companyID)
{
	CV_Goal goal = DB_IsGoalCommand(msg);
	if (goal.goal_type != -1) {
		return goal;
	}
	goal = DB_IsSubGoalCommand(msg);
	if (goal.goal_type != -1) {
		return goal;
	}
	strtolower(msg);
	/* cargo goals*/
	if     (msg[0] == 'a') goal.goal_type = CARGOQ;
	else if(msg[0] == 'i') goal.goal_type = CARGOI;
	else if(msg[0] == 't') goal.goal_type = CARGOT;

	const CargoSpec *cs;
	FOR_ALL_CARGOSPECS(cs) {
		char name[128];
		GetString(name, cs->name, lastof(name));
		strtolower(name);
		//DEBUG(console, 0, "checking %i '%s' '%s' %i %i", goal.goal_type, msg, name, (int)strlen(msg), (int)strlen(name));
		/* AI cargo commands !(A|I|T)<cargo_name> */
		if (goal.goal_type != -1 && strcmp(name, msg + 1) == 0) {
			goal.sub_goal = cs->Index();
			return goal;
		}
		/*cargo commands !<cargo_name> */
		else if (strcmp(name, msg) == 0) {
			// found command, display information and return
			CV_CargoMsg(cs->Index(), from_id, companyID);
			goal.goal_type = 0; //to satisfy return
			return goal;
		}
	}
	goal.goal_type = -1;
	return goal;
}

void CV_UpdateMaxTownSize() {
	Town *t;
	uint32 temp = 0;
	FOR_ALL_TOWNS(t) {
		if (!t->larger_town && t->cache.population > temp) {
			temp = t->cache.population;
		}
	}
	_max_town_size = temp;
}

uint32 CV_GetMaxTownSize() {
	return _max_town_size;
}
//scoring
void CV_Points(Company *c, int rank, Points *points)
{
	static int companies_count = 0;
	int bonus = 0;
	int best_bonus = 0;

	Money value = 0;
	static Money goal_value;
	static uint avggoaltime;
	static uint endtime;

	if (rank == 1) {
		//for first 5 games with new settings make target = first company value
		goal_value = (_target_goal > 0) ? _target_goal : c->goal_value_current;
		if(_settings_client.network.goal_value != 0 && !_settings_client.network.use_timetable){
			avggoaltime = DB_GetGameAvgTime();
			endtime = (uint)time(0);
		}
		else{
			avggoaltime = 0;
			endtime = 0;
		}
	}
	if (goal_value <= 0) {
		return;
	}

	value = c->goal_value_current;

	double vg_quotient = (double)value / (double)goal_value;

	if(vg_quotient < 0.15) return;

	if(rank == 1){
		companies_count = 0;
		Company *cc;
		FOR_ALL_COMPANIES(cc) {
			if ((cc->goal_value_current * 100 / goal_value) >= 15) companies_count++;
		}
	}

	double base = 0.0;
	if (value >= goal_value) {
		base = 5 * vg_quotient + 15.0;
	}
	else {
		base = 20.0 * vg_quotient;
	}

	int credits = 0;
	uint pos = 0;
	if (_settings_client.network.best_bonus) {
		pos = DB_IsBest(c);

		if      (pos == 1) { best_bonus = 15; credits += 12; }
		else if (pos == 2) { best_bonus = 10; credits += 8; }
		else if (pos == 3) { best_bonus = 7;  credits += 4; }
		else if (pos <= 10){ best_bonus = 5;  credits += 2; }
		else if (pos <  25){ best_bonus = 2;  credits += 1; }

		if (pos == 1) {
			CV_BroadcastMessage(MSG_BEST_GAME);
		}
		else if (pos < 26) {
			CV_BroadcastMessage(MSG_GAME_RANK, "u", pos);
		}
	}

	if(companies_count >= 3){
		switch (rank) {
			case 1: bonus = 10; credits += 4; break;
			case 2: bonus = 5;  credits += 2; break;
			case 3: bonus = 3;  credits += 1; break;
		}
	}

	//credits
	int ivg_quotient = (int)(vg_quotient * 100);
	if(ivg_quotient >= 50){
		credits += ivg_quotient >= 100 ? 8 : 4;
		credits /= c->max_players_at_once;
	}
	else credits = 0;
	points->credits = credits;

	//real game time modifier, only in goal based games
	double goal_time = 1.0;
	double finishtime = (double)(endtime - c->realtime_start);
	if(avggoaltime > 0 && finishtime > 0.0){
		goal_time = ((double)avggoaltime / finishtime  + 1.0) / 2.0;
		goal_time = min(goal_time, 2.0);
	}
	//years part, zero when goal based game
	int years = (avggoaltime == 0) ? (c->inaugurated_year - _settings_game.game_creation.starting_year) : 0;
	//enviroment modifier
	double env = ( ((double)years + 20.0) / 20.0 ) * ( ((double)companies_count + 7.0) / 8.0 ) * ( 2.0 / ((double)c->max_players_at_once + 1.0) );

	/*std::stringstream outs;
	outs << goal_value << '\t' << avggoaltime << '\t' << endtime;
	outs << '\t' << value << '\t' << vg_quotient << '\t' << rank << '\t' << companies_count << '\t' << base;
	outs << '\t' << pos << '\t' << best_bonus;
	outs << '\t' << goal_time << '\t' << finishtime << '\t' << '\t' << years << '\t' << c->max_players_at_once << '\t' << env;
	outs << '\t' << bonus;*/

	if(_settings_client.network.relative_rank){
		for(int i = 0; i < points->players; i++){
			double goal_part = (double)value / (double)goal_value;
			double average_score = (double)DB_GetClientsAvgScore(points->playerid[i]);
			//if player has no history, avg is value/value=1
			if(avggoaltime == 0){ //time based
				average_score = (average_score != 0.0) ? (double)value / average_score : 1.0;
			}
			else{ //goal based
				if(finishtime > 0.0 && average_score != 0.0){
					average_score = average_score / finishtime;
				}
				else average_score = 1.0;
			}
			int res = (int) (35.0 * atan((goal_part + 10 * average_score - 11) * env * goal_time * 0.1));

			points->ppoint[i] = res;
			//outs << '\t' << goal_part << '\t' << average_score << '\t' << res;
			//DEBUG(console, 0, "pid:%i, res:%i, gp:%5.1f, avg:%5.1f, env:%5.1f", points->playerid[i], res, goal_part, average_score, env);
		}
	}

	//DEBUG(console, 0, "avg: %u, mygt: %3.2f  cstart:%lld / %u", avggoaltime, goal_time, c->realtime_start, endtime);
	points->point = (int)(base * env * goal_time * (double)_settings_client.network.score_modifier / (double)_settings_client.network.score_divider) + bonus + best_bonus;

	/*outs << '\t' << points->point << "\n";
	FILE *f = fopen("./points.log", "a");
	if(f != NULL){
		//DEBUG(console, 0, "writing %s", outs.str().c_str());
		fputs(outs.str().c_str(), f);
		fclose(f);
	}*/
	//else DEBUG(console, 0, "notwriting %s", outs.str().c_str());
}
//--------------------------misc----------------------------------------------------
void CV_AnnoyPlayers()
{
	const NetworkClientInfo *ci;
	FOR_ALL_CLIENT_INFOS(ci) {
		if (strncmp(ci->client_name, "Player", 6) == 0 || strncmp(ci->client_name, "NA Player", 9) == 0) {
			CV_ClientMessage(MSG_CHANGE_NAME, ci->client_id);
		}
	}
}

void CV_SaveGameWithDate(int type)
{
	char realtime[32], msg[64];
	if(type == 0) {
		seprintf(msg, lastof(msg), "save save_replay/%u_end", _game_id);
	}
	else {
		char location[16];
		if(type == 1) strecpy(location, "admin", lastof(location));
		else if(type == 2) strecpy(location, "quest", lastof(location));
		time_t now = time(0);
		strftime(realtime, sizeof(realtime), "%F-%H%M%S", localtime(&now));
		seprintf(msg, lastof(msg), "save save_%s/%s_%u_%u", location, realtime, _settings_client.network.server_id, _game_id);
	}
	IConsoleCmdExec(msg);
}
//--------------------------/misc----------------------------------------------------
// ----- IRC -----
void CV_StartIrcThread()
{
	// Check if ircthread is running
	if (_irc_thread == NULL) {
		DEBUG(ircbot, 0, "Starting IRC Thread");
		// Start the thread for irc
		ThreadObject::New(&BotThread, (void*) &bot, &_irc_thread);
	}
}

void CV_StopIrcThread()
{
	DEBUG(ircbot, 0, "Stoping IRC Thread");
	bot.stopthreadrequest = true;
	// Join the Thread to wait its termination
	while (bot.mustrun) {
		CSleep(100);
	}
	_irc_thread = NULL;
	bot.ircstate = _settings_client.network.irc ? IRCBOT_STOPPED : IRCBOT_DISABLED;
}

void CV_StartOpenTTD()
{
	CV_StartIrcThread();
}

void CV_StopOpenTTD()
{
	CV_StopIrcThread();
}

void CV_SendIRC(const char * msg, ClientID from_id, bool allowServer, bool dbgcol, bool command)
{
	if (_settings_client.network.irc && bot.GetConnected() && (from_id != CLIENT_ID_SERVER || allowServer)) {
		const NetworkClientInfo *ci = NetworkClientInfo::GetByClientID(from_id);
		if (ci != NULL) {
			Company *c = Company::GetIfValid(ci->client_playas);
			std::string temp = "";
			if(_settings_client.network.irc_rainbow && c != NULL){
				// <NAME><COLOUR> message
				temp.append(ci->client_name).append("><").append(IRC_GetColour(c->colour));
				bot.SendToChannel(temp, msg);
			}
			else{
				if(dbgcol){
					//response to command
					if(command) temp.append("\3").append("15<CMD>").append(msg).append("\3");
					//neutral; server messages to all
					else temp.append("\3").append("15").append(msg).append("\3");
				}
				else temp.append(msg);
				bot.SendToChannel(ci->client_name, temp);
			}
		}
	}
}

void CV_SendIRCPriv(std::string name, std::string msg)
{
	if (_settings_client.network.irc && bot.GetConnected()) {
		bot.SendTo(name, msg);
	}
}

void CV_Parse_irc(std::string priv_command, std::string priv_name, int role, bool priv_from_channel)
{
	if (role == IRC_ADMIN || role == IRC_MOD ) { //only ADMIN or MOD can send irc command
		//DEBUG(ircbot, 4, "Command %s from %s role=%d", priv_command.c_str(), priv_name.c_str(), role);
		// Send the command to the chat command parser
		_irc_name = priv_name;
		ChatCommandCheck(priv_command.c_str(), NULL, true, role, *priv_command.c_str() != '!', priv_from_channel);
		_irc_name = "";
	}
}

static void BotThread(void *bot)
{
	// Thread for managing irc communication
	// Good to have a STATUS code : STARTRQ, STARTING, CONNECTED, RUNNING, STOPRQ, STOPING, STOPED
	DEBUG(ircbot, 0, "IrcBot Thread starting...");
	Bot *bo = (Bot *)bot;
	// let's start
	bo->mustrun = true;
	bo->ircstate = IRCBOT_STARTING;
	int start_counter = 100; //when bot is reseted, countdown to zero
	int sleepy = 100; //bot period execution in miliseconds

	while (bo->mustrun) {
		// Connection request
		if (bo->startrequest && !bo->GetConnected()) {
			if (bo->startnow == 0) {
				bo->startrequest = false;
				// CONNECT CODE
				bo->name = _settings_client.network.irc_name;
				DEBUG(ircbot, 0, "Connecting to %s", _settings_client.network.irc_server);
				if (bo->Connect(_settings_client.network.irc_server, "6667")) {
					DEBUG(ircbot, 0, "Connected to irc server");
					bo->startrequest = false;
					bo->restartrequest = false;
					bo->restarting = false;
					bo->running = true;
					bo->ircstate = IRCBOT_RUNNING;
				}
				else {
					DEBUG(ircbot, 0, "Cant connect, retry later");
					// retry later
					bo->startrequest = true;
					bo->startnow = start_counter;
					bo->ircstate = IRCBOT_NOCONNECT;
				}
			}
			else {
				bo->startnow--;
				bo->ircstate = IRCBOT_RESTART;
			}
		}
		//restart request
		if (bo->restartrequest) {
			if (bo->GetConnected() && !bo->stoprequest && !bo->restarting) {
				// disconnect, then connect after timeout
				DEBUG(ircbot, 0, "IRC Restart request, disconnecting...");
				bo->restarting = true;
				bo->stoprequest = true;
				bo->ircstate = IRCBOT_RESTART;
			}
			if (!bo->GetConnected() && !bo->running && !bo->startrequest) {
				DEBUG(ircbot, 0, "IRC Disconnected, reconnecting...");
				bo->startnow = start_counter;
				bo->startrequest = true;
				bo->ircstate = IRCBOT_RECONNECT;
			}
		}
		if (bo->running && !bo->GetConnected() && !bo->restartrequest) {
			DEBUG(ircbot, 0, "IRC Interrupted while connected");
			// Irc was connected and connection has been broken
			// let's try to connect again
			bo->running = false;
			bo->startnow = start_counter;
			bo->startrequest = true;
			bo->ircstate = IRCBOT_INTERRUPTED;
		}
		// Disconect request
		if (bo->GetConnected() && bo->stoprequest) {
			DEBUG(ircbot, 0, "IRC stop request, disconnecting...");
			bo->stoprequest = false;
			// DISCONNECT CODE
			bo->Quit("Leaving");
			bo->ircstate = IRCBOT_DISCONNECT;
			// SendQUIT or close connection
		}
		// Receive Loop
		if (bo->GetConnected()) {
			// check received queue
			bo->Receive();
			// Do some job
			bo->FrameLoop();
			bo->ircstate = IRCBOT_RUNNING;
		}
		// Thread stop request
		if (bo->stopthreadrequest) {
			if (!bo->waitingforstop) {
				bo->waitingforstop = true;
				if (bo->GetConnected()) {
					bo->stoprequest = true;
				}
			}
			if (!bo->GetConnected() && bo->waitingforstop) {
				bo->mustrun = false;
			}
			bo->ircstate = IRCBOT_STOPPING;
		}
		CSleep(sleepy);
		//DEBUG(ircbot, 1, "rqstart %d, rqstop %d, rqrestart %d, cnx %d, thstop %d, waitstop %d", bo->startrequest, bo->stoprequest, bo->restartrequest, bo->GetConnected(), bo->stopthreadrequest, bo->waitingforstop);
	}

	bo->mustrun = false;
	bo->startrequest = false;
	bo->stoprequest = false;
	bo->waitingforstop = false;
	bo->stopthreadrequest = false;
	bo->startnow = 0;
	bo->ircstate = IRCBOT_STOPPED;
	DEBUG(ircbot, 0, "Thread Stoped");
}

void IRC_Message(std::string msg)
{
	bot.SendTo(_irc_name, msg);
}

void IRC_bot_sign(uint16 index, const char * text, TileIndex tile){	//bot for sign notice
	if(strncmp(text, "admin ", 6) != 0 && strncmp(text, "!admin ", 7) != 0) return;
	if (!bot.GetConnected()) return;

	Sign *si;
	FOR_ALL_SIGNS(si) {
		if(si->index == index){
			Company *c = Company::GetIfValid(si->owner);
			if(c != NULL){
				if (strcmp(text, "admin ") == 0 || strcmp(text, "!admin ") == 0) {
					CV_TeamMessage(MSG_ADMIN_HELP, c->index);
				}
				else {
					std::string temp = "";
					char cxy[64];
					seprintf(cxy, lastof(cxy), "%ix%i", (int)(si->x / 16), (int)(si->y / 16));
					temp.append(c->name).append("><").append(IRC_GetColour(c->colour)).append(", ").append(cxy);
					bot.Notice(temp, text + 6);
					CV_BroadcastMessage(MSG_ADMIN_CALLED_PUB, "c", c->index);
					DB_LogMod("NOTE", NULL, 0, "", text + 6);
					CV_SaveGameWithDate(1);
					break;
				}
			}
		}
	}
}

// ----- /IRC -----
//--------------------------timetable----------------------------------------------------
bool CV_CheckTimeEnd()
{ //timetable
	return (time(0) >= _end_time);
}

bool CV_UnpauseServer()
{ //unpause server at 12:00, 15:00 ...? //timetable
	time_t now = time(0);
	if(now >= _start_time) return true;

	if (!_five_minutes_before_start_msg && _start_time <= now + 300) {
		_five_minutes_before_start_msg = true;
		CV_BroadcastMessage(MSG_NEXT_MINUTES, "i", 5);
	}
	else if (!_one_minute_before_start_msg && _start_time <= now + 60) {
		_one_minute_before_start_msg = true;
		CV_BroadcastMessage(MSG_NEXT_ONEMIN);
	}
	else if (!_ten_seconds_before_start_msg && _start_time <= now + 10) {
		_ten_seconds_before_start_msg = true;
		CV_BroadcastMessage(MSG_NEXT_SECONDS, "i", 10);
	}
	return false;
}
void CV_Restart()
{
	if (_game_end < 0) return;

	if (_game_end == 0) {
		switch (_restart) {
			case RESTART:
				StartNewGameWithoutGUI(GENERATE_NEW_SEED);
				break;
			case LOAD:
				SwitchToMode(SM_LOAD_GAME);
				break;
			case PAUSE:
				if(_pause_mode == 0) IConsoleCmdExec("pause");
				break;
			case QUIT:
				IConsoleCmdExec("quit");
				break;
			default:
				break;
		}
	}
	else {
		time_t restart_time = _restart_time - time(0);
		_game_end = max(min(_game_end, (int)restart_time), 0);

		if (_game_end % 10 == 0 && _restart != PAUSE) {
			if (_settings_client.network.goal == 0) {
				CV_BroadcastMessage(MSG_RESTARTING, "i", _game_end);
			}
			else {
				CV_BroadcastMessage(MSG_WINNER, "si", _winner_name, _game_end);
			}
			if(_game_end > 0) _game_end--; //to prevent double print of the same
		}
		//_game_end--;
	}
}

void CV_SetEnd()
{
	Company *c;
	FOR_ALL_COMPANIES(c) {
		DB_UpdateCompanyGame(c);
	}
	DB_UpdateGameRunning(false);
	if(_game_end == -1) _game_end = 60; //seconds
	_restart_time = time(0) + _game_end;
	if(_settings_client.network.game_runs != 0){
		_game_runs++;
		_game_runs = max(DB_SelectGameRuns(), _game_runs);
		if(_game_runs >= _settings_client.network.game_runs){
			_game_runs = _game_runs == 100 ? 0 : -1; //be off(0) or ready to launch(-1)
			_restart = QUIT; //after x games, quit game (external script should launch OpenTTD again)
		}
		DB_UpdateGameRuns(_game_runs);
	}

	IConsoleCmdExec("pause");
	if (HasBit(_settings_client.network.allow_save_replay, LSRMAP)) {
		CV_SaveGameWithDate(0);
	}
}
//----------------------------/timetable----------------------------
//----------------------------commands------------------------------
void CV_BanIP(const char * banip, int days, const char * by, const char * why, ClientID admod)
{
	DB_BanIP(banip, days, by, why);
	/* There can be multiple clients with the same IP, kick them all */
	NetworkClientSocket *cs;
	FOR_ALL_CLIENT_SOCKETS(cs) {
		if (cs->client_id != admod && cs->client_address.IsInNetmask(const_cast<char *>(banip))) {
			NetworkServerKickClient(cs->client_id);
		}
	}
}

void CV_Reset(int from_id, int companyid, bool resetme)
{
	const NetworkClientInfo *ci;
	NetworkClientInfo *ciMod = NetworkClientInfo::GetByClientID((ClientID)from_id);

	Company *p = Company::GetIfValid(companyid);
	if (p == NULL) return;
	if (p->index == 0 && _settings_client.network.goal == CITYBUILDER) return;
	//resetme
	if (resetme && ciMod != NULL) {
		if (p->index != ciMod->client_playas) return;
		int count = 0;
		FOR_ALL_CLIENT_INFOS(ci) {
			if (ci->client_playas == p->index) {
				count++;
			}
		}
		if (count != 1) {
			CV_ClientMessage(MSG_NOT_ALONE, from_id);
			return;
		}
		//if company has negative/low value, use resetme ban to prevent spamming companies
		if (_settings_client.network.resetme_ban != 0 && CV_CalculateCompanyGoalValue(p, CV) < 10000) {
			DB_SpecMinutes(ciMod, _settings_client.network.resetme_ban);
		}
		CV_ClientMessage(MSG_RESETME_DO, from_id);
		p->resetme = true;
		return;
	}
	//reset
	FOR_ALL_CLIENT_INFOS(ci) {//kick from company
		if (ci->client_playas == p->index) {
			NetworkServerDoMove(ci->client_id, COMPANY_SPECTATOR);
		}
	}
	CB_ResetCompanyStuff(p->index);

	DoCommandP(0, 2 | p->index << 16, CRR_MANUAL, CMD_COMPANY_CTRL);
}

void CV_ResetmeCheck()
{
	if(!_settings_client.network.allow_resetme) return;
	int count;
	Company *c;
	FOR_ALL_COMPANIES(c){
		if(!c->resetme) continue;
		count = 0;
		NetworkClientInfo *ci;
		FOR_ALL_CLIENT_INFOS(ci) {
			if (ci->client_playas == c->index) count++;
		}
		if(count > 1) c->resetme = false; //if more than one client, do not reset
		else{
			CV_TeamMessage(MSG_RESETME_DONE, c->index, "c", (uint)c->index);
			CB_ResetCompanyStuff(c->index);
			DoCommandP(0, 2 | c->index << 16, CRR_MANUAL, CMD_COMPANY_CTRL);
		}
	}
}

void CV_ShowTargetMessage(int from_id)
{
	if (_target_goal <= 0) {
		CV_ClientMessage(MSG_NO_TARGET, from_id);
	}
	else {
		char svalue[16];
		CV_ParseValue((double)_target_goal, svalue);
		CV_ClientMessage(MSG_TARGET, from_id, "sg", svalue, _settings_client.network.goal, _settings_client.network.subgoal, GM_UNITS);
	}
}

void CV_CargoMsg(CargoID cargo, int from_id, int companyID)
{
	int count = 0;
	Company *c;
	FOR_ALL_COMPANIES(c){
		if (c->index == 0 && _settings_client.network.goal == CITYBUILDER) {
			continue;
		}
		count++;
		char ms1[64];
		char ms2[64];
		CV_ParseValue(c->cargo_income[cargo], ms1);
		CV_ParseValue(c->cargo_units[cargo], ms2);

		const CargoSpec *cs = CargoSpec::Get(cargo);
		char units[32];
		SetDParam(0, 0);
		GetString(units, cs->quantifier, lastof(units));
		for (int i = 0; i != sizeof(units); i++) {
			//get the quantifier, remove numbers, separator and minus
			if (!((units[i] >= '0' && units[i] <= '9') || units[i] == ',' || units[i] == '-')) {
				strecpy(units, units + i, lastof(units));
				break;
			}
		}
		CV_ClientMessage(MSG_CARGOMSG, from_id, "csssg", (uint)c->index, ms2, units, ms1, INCOME, -1, GM_UNITS);
	}
	if(count == 0) CV_ClientMessage(MSG_NO_COMPANIES, from_id);
}
//is IP num between 0;255 ?
bool CV_IsValidIPnum(const char * cnum, int min = 0, int max = 255){
	int len = strlen(cnum);
	if(len == 0 || len > 3) return false; //minmax length
	for(int i = 0; i < len; i++){
		if(*cnum < '0' || *cnum > '9') return false; //bad char
	}
	int num = atoi(cnum);
	return (num >= min && num <= max);
}

bool CV_IsValidIP(const char * ip){
	if(strlen(ip) > 18) return false; //max lenght as 000.000.000.000/00
	char ipa[24];
	strecpy(ipa, ip, lastof(ipa));
	char cnum[5][8];
	char * pnum;
	int num_cnt = 0;

	pnum = strchr(ipa, '/');
	if(pnum != NULL){
		if(strlen(pnum) > 3) return false; //limit length(/xx)
		strecpy(cnum[4], pnum + 1, lastof(cnum[4]));
		if(!CV_IsValidIPnum(cnum[4], 0, 16) )return false;
		*pnum = '\0';
	}

	pnum = strtok(ipa, ".");
	while(pnum != NULL){
		strecpy(cnum[num_cnt], pnum, lastof(cnum[num_cnt]));
		if(!CV_IsValidIPnum(cnum[num_cnt])) return false;
		num_cnt++;
		if(num_cnt > 4) return false; //only 4 numbers
		pnum = strtok(NULL, ".");
	}
	return num_cnt == 4;
}
//----------------------------/commands----------------------------
//----------------------------loops--------------------------------
/*
	Sequence
	- CV_MonthlyLoop - NetworkGameLoop->StateGameLoop
	- CV_YearlyLoop - NetworkGameLoop->StateGameLoop
	- CV_Frame - NetworkGameLoop->NetworkServer_Tick
	- CV_DailyLoop - CV_Frame
*/
void CV_Frame()
{ // do every server frame
	YearMonthDay ymd;
	ConvertDateToYMD(_date, &ymd);

	if (ymd.day != _frame_day) { //find a day, if new day, execute daily loop
		_frame_day = ymd.day;
		CV_DailyLoop();
	}

	if (_next_game_msg && ((_pause_mode & PM_PAUSED_NORMAL) != PM_UNPAUSED) && CV_UnpauseServer()) {//timetable
		CV_UnpauseGame();
	}
	else if(_starts_paused == 0 && ((_pause_mode & PM_PAUSED_GAME_SCRIPT) != PM_UNPAUSED)){
		_starts_paused = 1; //GS paused the game
	}
	else if(_starts_paused == 1 && ((_pause_mode & PM_PAUSED_GAME_SCRIPT) == PM_UNPAUSED)){
		_starts_paused = 2;
		DB_UpdateGameLaunch(); //update start time when GS unpauses
	}

	if (_frame_counter % 30 == 0) { //check for game end, 30:31 is 1 sec in game, 70:74 is 1 day in game
		CV_Restart();
	}
}
void CV_DailyLoop()
{
	CV_CheckScores();
	if (_date % 3 == 0) {
		CV_AnnoyPlayers();
		if (_citybuilder) {
			CB_UpdateTownStrings();
		}
	}

	//CompanyByte old = _current_company;
	//_current_company = OWNER_DEITY;
	//DoCommandP(t->xy, t->index, 1, CMD_EXPAND_TOWN);
	//_current_company = old;

}
void CV_MonthlyLoop()
{
	if (_settings_client.network.cv_minigoals > 0 && _cur_month > 0) {
		CV_MiniGoalCheck();
	}
	if (_game_end == -1){
		Company *c;
		FOR_ALL_COMPANIES(c) {
			DB_UpdateCompanyGame(c);
			if (c->houses >= _settings_client.network.cv_max_houses) {
				c->houses -= _settings_client.network.cv_max_houses;
			}
			else {
				c->houses = 0;
			}
		}
		DB_UpdateGameRunning(true);
	}
	if (_settings_client.network.goal == CITYBUILDER) {
		CV_UpdateMaxTownSize();
		CB_CheckCityGrowth();
		CB_UpdateDaysThisMonth(_cur_month);
	}
	DB_LoadMsgs(0, OTTD_AD);
}
void CV_YearlyLoop()
{
	if (_settings_client.network.goal == CITYBUILDER && !_settings_client.network.blitz_mode) {
		if (_cur_year - _settings_game.game_creation.starting_year == _settings_client.network.cb_growth_inc) {
			IConsoleCmdExec("setting economy.town_growth_rate 3");
		}
		else if (_cur_year - _settings_game.game_creation.starting_year == _settings_client.network.cb_growth_inc * 2) {
			IConsoleCmdExec("setting economy.town_growth_rate 4");
		}
	}
	if (_settings_client.network.no_new_company_last_year && _settings_client.network.game_length_years != 0
			&& _cur_year - _settings_game.game_creation.starting_year == _settings_client.network.game_length_years - _settings_client.network.no_new_company_last_year) {
		_settings_client.network.max_companies = 0;
	}

	//broadcast stats
	if(_settings_client.network.goal) {
		//only do when not the end
		if(_settings_client.network.game_length_years + _settings_game.game_creation.starting_year > _cur_year){
			Company *c;
			CV_SendScore(DESTTYPE_BROADCAST, DESTTYPE_TEAM, _settings_client.network.goal, _settings_client.network.subgoal);
			FOR_ALL_COMPANIES(c) {
				c->last_year_goal_value = CV_CalculateCompanyGoalValue(c, _settings_client.network.goal, _settings_client.network.subgoal);
				c->owned_land = 0;
			}
		}
		if(_settings_client.network.goal == DOUBLEINCOME && _settings_client.network.subgoal > 0) {
			Company *c;
			Money first_year_income = (Money)_settings_client.network.subgoal;
			FOR_ALL_COMPANIES(c){
				CV_Check_Double_Income_Years(c, first_year_income);
			}
		}
	}
	if (_settings_client.network.cv_minigoals) {
		Company *c;
		FOR_ALL_COMPANIES(c){
			CV_Check_Double_Income_Years(c, 200000);
		}
		CV_MiniGoalCheck();
	}
	CV_UpdateCompanyClientCount();
}
//----------------------------/loops----------------------------------------------------
void CV_UpdateStationCount()
{
	Station *s;
	uint st_count[MAX_COMPANIES];
	for (uint i = 0; i < MAX_COMPANIES; i++) {
		st_count[i] = 0;
	}

	FOR_ALL_STATIONS(s) {
		if (!Company::IsValidID(s->owner)) continue;
		byte facil = FACIL_TRAIN | FACIL_TRUCK_STOP | FACIL_BUS_STOP | FACIL_AIRPORT | FACIL_DOCK;
		if (s->facilities & facil) {
			st_count[s->owner]++;
		}
	}
	Company *c;
	FOR_ALL_COMPANIES(c) {
		c->station_count = max(c->station_count, st_count[c->index]);
	}
}

void CV_UpdateTrainCount()
{
	const Vehicle *v;
	uint trains[MAX_COMPANIES];
	for (uint i = 0; i < MAX_COMPANIES ; i++) {
		trains[i] = 0;
	}

	FOR_ALL_VEHICLES(v) {
		if (Company::IsValidID(v->owner) && v->IsPrimaryVehicle() && v->type == VEH_TRAIN){
			trains[v->owner]++;
		}
	}
	Company *c;
	FOR_ALL_COMPANIES(c) {
		c->train_count = max(c->train_count, trains[c->index]);
	}
}

void CV_UpdateTownQuest() {
	Town *t;
	FOR_ALL_TOWNS(t) {
		for (uint i = 0; i < MAX_COMPANIES ; i++) {
			if (t->water_this_month[i] == true) {
				t->months_with_water[i]++;
			}
			else {
				t->months_with_water[i] = 0;
			}
			if (t->food_this_month[i] == true) {
				t->months_with_food[i]++;
			}
			else {
				t->months_with_food[i] = 0;
			}
			t->food_this_month[i] = false;
			t->water_this_month[i] = false;
		}
	}
}

void CV_UnpauseGame()
{
	char msg[128];
	//char landscape [16];
	//set terraform limits - needed when loading savegames
	seprintf(msg, lastof(msg), "setting construction.terraform_per_64k_frames %u", _settings_newgame.construction.terraform_per_64k_frames);
	IConsoleCmdExec(msg);
	seprintf(msg, lastof(msg), "setting construction.terraform_frame_burst %u", _settings_newgame.construction.terraform_frame_burst);
	IConsoleCmdExec(msg);
	if(_settings_client.network.multiple_ind_on_newgame){
		IConsoleCmdExec("setting multiple_industry_per_town 1");
	}

	seprintf(msg, lastof(msg), "setting network.max_companies %u", _max_comp);
	IConsoleCmdExec(msg);
	IConsoleCmdExec("unpause");

	_next_game_msg = false;
	CV_BroadcastMessage(MSG_GAME_START);
	std::string goal = "";
	if (_settings_client.network.goal != 0) {
		goal = DB_LoadGoalMessage(_settings_client.network.goal, _settings_client.network.subgoal, GM_NAME);
	}

	CV_SendIRC(DB_LoadMessage(MSG_GAME_STARTED, "ssmi", _settings_client.network.irc_name, goal.c_str(), (MSG_TEMPERATE + _settings_game.game_creation.landscape), (int)_settings_game.game_creation.starting_year).c_str(), CLIENT_ID_SERVER, true, true);
	DB_Next_goal(); //next goal
	DB_UpdateGameLaunch(); //update start time
}

//----------------goals-------------------------------------------------------------------

void CV_Factory(const IndustrySpec *indspec, const Industry *ind)
{
	Company *c = Company::GetIfValid(_current_company);
	if (c == NULL) return;
	c->industry_count[ind->type][ind->selected_layout]++;
	//exclude Lumber Mills from Raw count, ID 25 may be primary industry in ECS/FIRS
	if (indspec->IsRawIndustry() && ind->type != 25) { //IT_LUMBER_MILL
		c->raw_industry_count++;
	}
	else{
		c->factories_count++;
	}
	if (_settings_client.network.private_factories) {
		//this allows claiming industries by keeping a list of "reserved" tiles around them.
		char industryname [64];
		SetDParam(0, indspec->name);
		GetString(industryname, indspec->name, lastof(industryname));
		if (indspec->produced_cargo[0] != CT_INVALID || indspec->produced_cargo[1] != CT_INVALID) {
			if (_settings_client.network.disable_private_banks && indspec->produced_cargo[0] == CT_VALUABLES && _settings_game.game_creation.landscape == LT_TEMPERATE) return;
			/*zone*/
			TileArea a = ind->location;
			int sx = TileX(a.tile) - _settings_client.network.private_factories_area;
			int sy = TileY(a.tile) - _settings_client.network.private_factories_area;

			sx = max(sx, 1);
			sy = max(sy, 1);
			TileIndex x = TileXY(sx, sy);

			TileArea b = ind->location;
			int sx2 = TileX(b.tile) + b.w + _settings_client.network.private_factories_area - 1;
			int sy2 = TileY(b.tile) + b.h + _settings_client.network.private_factories_area - 1;

			sx2 = min((int)MapSizeX() - 2, sx2);
			sy2 = min((int)MapSizeY() - 2, sy2);

			TileIndex y = TileXY(sx2, sy2);

			a.Add(x);
			a.Add(y);

			Nobuildzone nz;
			nz.area = a;
			nz.owner = _current_company;
			_no_build_zone.push_back(nz);

			char company_name[NETWORK_COMPANY_NAME_LENGTH];
			SetDParam(0, _current_company);
			GetString(company_name, STR_COMPANY_NAME, lastof(company_name));
			//std::string cn = "";
			//cn.append(company_name);
			//std::string in = "";
			//in.append(industryname);
			//CV_BroadcastMessage(MSG_IND_BUILT, "ss", cn.c_str(), in.c_str()); - DISABLED to not spam chat
			std::string s = DB_LoadMessage(MSG_OWNEDBY, "s", company_name);
			CB_PlaceSign(ind->location.tile, (s.length() <= 30 ? s.c_str() : company_name), _current_company);
		}
	}
}
void CV_FoundTown(const Town *t){
	Company *c = Company::GetIfValid(_current_company);
	if (c != NULL) c->founded_town_count++;
	//t->owner = c->index;
}
void CV_Subsidised(CompanyID cid){
	Company *c = Company::GetIfValid(cid);
	if (c != NULL) c->subsidies_count++;
}
//-----------------------------------------/goals---------------------------------------------
//----------------minis-------------------------------------------------------------------
void CV_Check_MiniGoals()
{
	if (_settings_client.network.cv_minigoals) {
		NetworkClientInfo *ci;
		FOR_ALL_CLIENT_INFOS(ci) {
			if (ci->player_id == 0) continue;
			Company *c = Company::GetIfValid(ci->client_playas);
			if (c != NULL) {
				//check only for company owner
				if (c->client_owner == ci->player_id && c->minigoal < _settings_client.network.cv_minigoals){
					DB_CheckMinigoals(ci, c);
				}
			}
		}
	}
}
void CV_MiniGoals(int id, int client_to_show)
{
	NetworkClientInfo *ci = NetworkClientInfo::GetByClientID((ClientID)id);
	if (ci == NULL) return;
	if (_settings_client.network.cv_minigoals == 0) {
		CV_ClientMessage(MSG_NO_QUEST, ci->client_id);
		return;
	}
	if (ci->player_id == 0) {
		CV_ClientMessage(MSG_LOGGED_NOT, ci->client_id);
		return;
	}

	Company *c;
	if(client_to_show != INVALID_CLIENT_ID){
		NetworkClientInfo *ci2 = NetworkClientInfo::GetByClientID((ClientID)client_to_show);
		if(ci2 == NULL) return;
		c = Company::GetIfValid(ci2->client_playas);
		if(ci2->player_id == 0 || c == NULL) return;
	}
	else{
		c = Company::GetIfValid(ci->client_playas);
	}

	if (c != NULL && (c->minigoal >= _settings_client.network.cv_minigoals)) {
		CV_ClientMessage(MSG_MAX_QUESTS, ci->client_id);
	}
	else {
		//if no owner, add current
		if (c != NULL && c->client_owner == 0 && client_to_show == INVALID_CLIENT_ID){
			c->client_owner = ci->player_id;
		}
		DB_MinigoalsList(ci, client_to_show);
	}
}
/* check quest every new year (year loop) or every month (month loop) except month 0 - to have updated data on 1st month from yearly loop */
void CV_MiniGoalCheck(){
	CV_UpdateTownQuest();
	CV_UpdateStationCount();
	CV_UpdateTrainCount();
	CV_Check_MiniGoals();
}
//------------------------------------------------/minis--------------------------------------
//-------------------------login-------------------------------
void CV_Login(int from_id, char * name, char * pass, bool from_register)
{
	NetworkClientInfo * ci = NetworkClientInfo::GetByClientID((ClientID)from_id);
	if (ci == NULL) return;
	if (ci->player_id != 0) { //logged?
		CV_ClientMessage(MSG_LOGGED_ALREADY, from_id);
		return;
	}
	if (DB_Connected()) {
		int client_id = DB_CompClientPass(from_id, name, pass);
		if (client_id > INVALID_CLIENT) {
			int id_ip = DB_GetIPID(ci);
			if (id_ip == 0) {//add ip to ip
				id_ip = DB_InsertIP(ci);
			}
			DB_InsertIPtoClient(id_ip, client_id);
			ci->player_id = (uint16)client_id;
			ci->player_role = DB_GetRole(ci->player_id);
			if(!from_register) {
				if (NetworkFindName(name, lastof(name))) {
					strecpy(ci->client_name, name, lastof(ci->client_name));
				}
				NetworkUpdateClientInfo(ci->client_id);
			}
			CV_ClientMessage(MSG_LOGGED_AS, from_id, "s", ci->client_name);
			CV_ClientToCompany(ci, ci->client_playas);
			CV_SetCompanyOwner(ci->client_playas, ci->player_id);
			CV_SyncCB(ci->client_id, true); //activate admin in nova client
		}
		else {
			CV_ClientMessage(MSG_WRONG_LOGIN, from_id);
		}
	}
}
void CV_ChangeName(NetworkClientInfo * ci, char * new_name)
{
	if (ci != NULL) {
		int client_id = DB_GetPlayerID(ci, new_name);
		CV_SetPlayerID(ci, client_id);
		char client_name[NETWORK_CLIENT_NAME_LENGTH];
		if (client_id == VALID_USER || !CV_IsValidClientName(ci->client_id, new_name)) { //not recognized and name is in db
			strecpy(client_name, "NA Player", lastof(client_name));
		}
		else{
			strecpy(client_name, new_name, lastof(client_name));
		}
		CV_ClientToCompany(ci, ci->client_playas);
		/* Display change */
		if (strcmp(ci->client_name, client_name) != 0 && NetworkFindName(client_name, lastof(client_name))) {
			NetworkTextMessage(NETWORK_ACTION_NAME_CHANGE, CC_DEFAULT, false, ci->client_name, client_name);
			strecpy(ci->client_name, client_name, lastof(ci->client_name));
			NetworkUpdateClientInfo(ci->client_id);
		}
	}
}

bool CV_IsValidClientName(int from_id, const char * name){
	int len = (int)strlen(name);
	if(len < 2){
		CV_ClientMessage(MSG_NICK_SHORT, from_id);
		return false;
	}

	char bufname[NETWORK_CLIENT_NAME_LENGTH];
	strecpy(bufname, name, lastof(bufname));
	bool latinok = false;
	strtolower(bufname);
	for(int i = 0; i < len; i++){
		if(bufname[i] >= 'a' || bufname[i] >= 'z') latinok = true;
	}

	if(!latinok){
		CV_ClientMessage(MSG_NICK_LATIN, from_id);
		return false;
	}
	return true;
}

void CV_Join(NetworkClientInfo *ci)
{//someone has joined server
	CV_ChangeName(ci, ci->client_name);
	if (_settings_client.network.goal == 0) {
		CV_ClientMessage(MSG_WELCOME, ci->client_id);
	}
	else {
		CV_ClientMessage(MSG_WELCOME_GOAL, ci->client_id);
	}
	CV_ClientMessage(MSG_HOSTING, ci->client_id);
	CV_PrintGameInfoTimes(ci->client_id);
}
void CV_SetPlayerID(NetworkClientInfo *ci, int temp_id)
{
	ci->player_role = 0;
	if (temp_id == VALID_USER) {//not recognized and name is in web db
		ci->player_id = 0;
		CV_ClientMessage(MSG_LOGIN_FAIL, ci->client_id);
	}
	else if (temp_id == INVALID_USER) {//not recognized and name is not in db
		ci->player_id = 0;
		CV_ClientMessage(MSG_REG_LOGIN, ci->client_id);
	}
	else {
		ci->player_id = temp_id;
		ci->player_role = DB_GetRole(ci->player_id);
		CV_ClientMessage(MSG_RECOGNIZED, ci->client_id);
	}
}

//-------------------------/login-------------------------------
void CV_ParseValue(double value, char * ms)
{
	char MK = ' ';
	if ((fabs(value) >= 1e+9)) {
		MK = 'G';
		value = value / 1e+9;
	}
	else if ((fabs(value) >= 1e+6)) {
		MK = 'M';
		value = value / 1e+6;
	}
	else if ((fabs(value) >= 1e+3)) {
		MK = 'k';
		value = value / 1e+3;
	}

	if (MK == ' ') sprintf(ms, "%i", (int)value);
	else sprintf(ms, "%3.1f %c", value, MK);
}

void CV_PrintGameInfoTimes(int from_id)
{
	if (_settings_client.network.use_timetable) DB_LoadGameStarts(from_id);
	char ctime[8];
	tm *time;
	if (!_next_game_msg) {
		if (_settings_client.network.use_timetable) {
			time = localtime(&_end_time);
			strftime(ctime, 8, "%H:%M", time);
			CV_ClientMessage(MSG_GAME_ENDTIME, from_id, "s", ctime);
		}
	}
	else {
		time = localtime(&_start_time);
		strftime(ctime, 8, "%H:%M", time);
		if (_settings_client.network.goal == 0) {
			CV_ClientMessage(MSG_NEXT_GAME, from_id, "s", ctime);
		}
		else {
			CV_ClientMessage(MSG_NEXT_GAME_GOAL, from_id, "s", ctime);
		}
	}
}

void CV_PrintTimeLeft(int from_id)
{
	if(_game_end >= 0){
		CV_ClientMessage(MSG_GAME_ENDED, from_id);
		return;
	}
	time_t now = time(0);
	if (!_next_game_msg) {//time to end
		if (_settings_client.network.use_timetable) {
			uint sec = _end_time - now;
			if (_settings_client.network.game_length_years == 0) {
				CV_ClientMessage(MSG_TIMELEFT, from_id, "T", sec);
			}
			else {
				CV_ClientMessage(MSG_TIMELEFT_TIME, from_id, "Tii", sec, (_settings_client.network.game_length_years + _settings_game.game_creation.starting_year - _cur_year) - 1, 11 - _cur_month);
			}
		}
		else if (_settings_client.network.game_length_years != 0) {
			CV_ClientMessage(MSG_TIMELEFT_DATE, from_id, "ii", (_settings_client.network.game_length_years + _settings_game.game_creation.starting_year - _cur_year) - 1, 11 - _cur_month);
		}
		else {
			CV_ClientMessage(MSG_GOAL_END, from_id);
		}
	}
	else {// time to start
		uint sec = (_start_time - now);
		CV_ClientMessage(MSG_TIMETOSTART, from_id, "T", sec);
	}
}

//-------client/company changes------------
void CV_CompanyBankrupt(Company *c)
{
	if (_game_end == -1) {
		CB_ResetCompanyStuff(c->index);
		DB_UpdateCompanyGameKilled(c->idcompany, 1);
	}
}
void CV_NewComp(NetworkClientInfo *ci)
{
	//find comp name in ottd company
	//if not found create new
	//add ottd company game with index^^
	Company *c = Company::GetIfValid(ci->client_playas);
	if(c == NULL) return;
	uint company_id = 0;
	char company_name[NETWORK_COMPANY_NAME_LENGTH];

	SetDParam(0, c->index);
	GetString(company_name, STR_COMPANY_NAME, lastof(company_name));
	company_id = DB_GetCompanyID(company_name);
	if (company_id == 0) {//add new
		company_id = DB_AddCompany(company_name);
	}
	c->idcompany = DB_AddCompanyGame(company_id, c);

	CV_ClientToCompany(ci, c->index); //add comp = move player to company

	CV_SetCompanyOwner(c->index, ci->player_id);

	//to prevent spamming new companies, con:when player drops, it wont let him back into company, disable this for now
	//if(!DB_IsAdmin(ci->client_id)) DB_SpecMinutes(ci, max(60, (int)_settings_client.network.resetme_ban));
}
void CV_SetCompanyOwner(CompanyID c_index, uint16 player_id){
	Company *c = Company::GetIfValid(c_index);
	if(c != NULL && c->client_owner == INVALID_CLIENT && player_id != 0){
		c->client_owner = player_id;
	}
}
void CV_ClientToCompany(NetworkClientInfo *ci, CompanyID to_company_id) {
	if (ci->player_id == 0 || to_company_id == COMPANY_SPECTATOR) return;
	const Company *c = Company::GetIfValid(to_company_id);
	if(c != NULL){
		DB_InsertGameCompanyClient(ci->player_id, c->idcompany);
	}
}
void CV_CompanyRenamed(int c_index)
{//find c_index in ottd_company_game...
	char company_name[NETWORK_COMPANY_NAME_LENGTH];
	Company *c = Company::GetIfValid(c_index);
	SetDParam(0, c->index);
	GetString(company_name, STR_COMPANY_NAME, lastof(company_name));
	uint company_id = 0;
	company_id = DB_GetCompanyID(company_name);
	if (company_id == 0) {//add new
		company_id = DB_AddCompany(company_name);
	}
	DB_UpdateCompanyGameID(company_id, c);
}
void CV_SavedDec(int companyid){
	Company *c = Company::GetIfValid(companyid);
	if(c != NULL) c->saved--;
}
void CV_CompanySanityCheck(NetworkClientInfo *ci){
	Company *c = Company::GetIfValid(ci->client_playas);
	if(c != NULL){
		if(c->cmd_bad > 10 && c->cmd_good < 10){
			DB_SpecMinutes(ci, 3600); //reward player in company used probably only for clearing and terraforming with 1h play ban
			DB_Log(DBLCHAT, ci, 0, 77, 0, 0, "SUSPICIOUS");
		}
	}
}

void CV_MessageTerraform(const Company *c){
	CV_TeamMessage(MSG_TERRA_NOW, c->index, "uu", _settings_game.construction.terraform_frame_burst - (c->terraform_limit >> 16), _settings_game.construction.terraform_frame_burst);
}
//-------/client/company changes-----------

bool CV_AllowSellVehicle(TileIndex tile, uint32 p1)
{
	Vehicle *v = Vehicle::GetIfValid(GB(p1, 0, 20));
	if (v == NULL) return true;

	Vehicle *front = v->First();

	if (front->vehstatus & VS_CRASHED) return true;
	if (!front->IsStoppedInDepot()) return true;

	VehicleType vehicle_type = v->type;
	if (vehicle_type == VEH_TRAIN && GB(p1, 20, 12)) {
		Train *vv = Train::GetIfValid(GB(p1, 0, 20));
		if (vv != NULL) {
			for (Train *t = vv; t != NULL; t = t->Next()) {
				const Engine *e = Engine::GetIfValid(t->engine_type);
				if (e != NULL) {
					CommandCost value(EXPENSES_NEW_VEHICLES, e->GetCost());
					if ((t->value > value.GetCost() * 80 / 100) && (t->replaced || t->tile_from_depot != tile)) {
						return false;
					}
				}
			}
		}
	}
	else {
		const Engine *e = Engine::GetIfValid(v->engine_type);
		if (e != NULL) {
			CommandCost value(EXPENSES_NEW_VEHICLES, e->GetCost());
			if ((v->value > value.GetCost() * 80 / 100) && (v->replaced || v->tile_from_depot != tile)) {
				return false;
			}
		}
	}
	return true;
}

bool CV_IsAreaCommand(OrthogonalTileArea *area, CommandPacket *cp)
{
	byte cmd = (cp->cmd & CMD_ID_MASK);
	bool area_command = false;
	if ((cmd == CMD_BUILD_AIRPORT) ||
		(cmd == CMD_BUILD_RAILROAD_TRACK) ||
		(cmd == CMD_BUILD_RAIL_STATION) ||
		(cmd == CMD_BUILD_LONG_ROAD)||
		(cmd == CMD_CLEAR_AREA) ||
		(cmd == CMD_BUILD_CANAL) ||
		(cmd == CMD_LEVEL_LAND) ||
		(cmd == CMD_BUILD_BRIDGE) ||
		(cmd == CMD_PLANT_TREE)) {

		area_command = true;
		if ((cmd == CMD_BUILD_RAIL_STATION)) {
			Axis axis      = Extract<Axis, 4, 1>(cp->p1);
			byte numtracks = GB(cp->p1,  8, 8);
			byte plat_len  = GB(cp->p1, 16, 8);

			int w_org, h_org;
			if (axis == AXIS_X) {
				w_org = plat_len;
				h_org = numtracks;
			}
			else {
				h_org = plat_len;
				w_org = numtracks;
			}
			area->Add(cp->tile);
			area->Add(TileXY(TileX(cp->tile) + w_org, TileY(cp->tile) + h_org));
		}
		else if (cmd == CMD_PLANT_TREE) {
			area->Add(cp->tile);
			area->Add(cp->p2);
		}
		else if (cmd == CMD_BUILD_AIRPORT) {
			const AirportSpec *as = AirportSpec::Get(cp->p1);
			if (!as->IsAvailable()) return false;
			int w = as->size_x;
			int h = as->size_y;
			area->Add(cp->tile);
			area->Add(TileXY(TileX(cp->tile) + w, TileY(cp->tile) + h));
		}
		else {
			area->Add(cp->tile);
			area->Add(cp->p1);
		}
	}
	return area_command;
}
bool CV_CheckHouses(CommandPacket *cp, const NetworkClientInfo *cs)
{
	if (cp->p1 >= MapSize()) return true;
	Company *c = Company::GetIfValid(cs->client_playas);
	if (c != NULL) {
		int houses = 0;
		CompanyByte oldc = _current_company;
		_current_company = c->index;
		Money money = GetAvailableMoneyForCommand();
		CommandCost cost(EXPENSES_CONSTRUCTION);
		TileIndex tile = cp->tile;
		OrthogonalTileArea ta(tile, cp->p1);
		TileIterator *iter = HasBit(cp->p2, 0) ? (TileIterator *)new DiagonalTileIterator(tile, cp->p1) : new OrthogonalTileIterator(ta);
		for (; *iter != INVALID_TILE; ++(*iter)) {
			TileIndex t = *iter;
			CommandCost ret = DoCommand(t, 0, 0, DC_QUERY_COST, CMD_LANDSCAPE_CLEAR);
			if (ret.Failed()) {
				continue;
			}
			money -= ret.GetCost();
			if (ret.GetCost() > 0 && money < 0) {
				_current_company = oldc;
				delete iter;
				return true;
			}
			if (money >= 0 && IsTileType(t, MP_HOUSE)) {
				houses++;
				if ((c->houses + houses) > _settings_client.network.cv_max_houses) {
					CV_ClientMessage(MSG_HOUSES_LIM, cs->client_id, "i", _settings_client.network.cv_max_houses);
					_current_company = oldc;
					delete iter;
					return false;
				}
			}
		}
		c->houses += houses;
		_current_company = oldc;
		delete iter;
	}
	return true;
}

bool CV_CheckPrivateFactoryArea(CommandPacket *cp, const NetworkClientInfo *cs)
{
	byte cmd = (cp->cmd & CMD_ID_MASK);
	uint sx = TileX(cp->tile);
	uint sy = TileY(cp->tile);
	TileIndex t = TileXY(sx, sy);
	OrthogonalTileArea area_new_station;
	if (cmd == CMD_BUILD_ROAD_STOP || cmd == CMD_BUILD_DOCK) {
		area_new_station = OrthogonalTileArea::OrthogonalTileArea(t, t);
	}
	else if (cmd == CMD_BUILD_AIRPORT) {
		const AirportSpec *as = AirportSpec::Get(cp->p1);
		if (!as->IsAvailable()) return true;
		int w = as->size_x;
		int h = as->size_y;
		area_new_station = OrthogonalTileArea::OrthogonalTileArea(t, w, h);
	}
	else {
		Axis axis      = Extract<Axis, 4, 1>(cp->p1);
		byte numtracks = GB(cp->p1,  8, 8);
		byte plat_len  = GB(cp->p1, 16, 8);

		int w_org, h_org;
		if (axis == AXIS_X) {
			w_org = plat_len;
			h_org = numtracks;
		}
		else {
			h_org = plat_len;
			w_org = numtracks;
		}
		area_new_station = OrthogonalTileArea::OrthogonalTileArea(t, w_org, h_org);
	}
	if (_settings_client.network.private_factories) {
		for (uint i = 0; i < _no_build_zone.size(); i++) {
			if (_no_build_zone[i].area.Intersects(area_new_station) && _no_build_zone[i].owner != cs->client_playas) {
				CV_ClientMessage(MSG_NBZ_IND, cs->client_id);
				return false;
			}
		}
	}
	if (_settings_client.network.first_station_protection) {
		if (_cur_year == _settings_game.game_creation.starting_year && _cur_month <= 6) {
			Company *c;
			FOR_ALL_COMPANIES(c) {
				if (Station::IsValidID(c->first_station) && (c->index != cs->client_playas)) {
					Station *st = Station::GetIfValid(c->first_station);

					uint plusxy = 10; //10 tiles around station sign
					int x1 = TileX(st->xy) - plusxy;
					int y1 = TileY(st->xy) - plusxy;
					x1 = max(1, x1);
					y1 = max(1, y1);
					uint x2 = TileX(st->xy) + plusxy;
					uint y2 = TileY(st->xy) + plusxy;
					x2 = min(MapSizeX() - 2, x2);
					y2 = min(MapSizeY() - 2, y2);
					OrthogonalTileArea area(TileXY(x1, y1), TileXY(x2, y2));
					if (area.Intersects(area_new_station)) {
						CV_ClientMessage(MSG_PRIVATE_AREA, cs->client_id);
						return false;
					}
				}
			}
		}
	}
	return true;
}

bool CV_CheckPrivateTownArea(CommandPacket *cp, const NetworkClientInfo *cs)
{
	byte cmd = (cp->cmd & CMD_ID_MASK);
	if (cmd == CMD_DO_TOWN_ACTION) {
		Town *t = Town::GetIfValid(cp->p1);
		if (t != NULL && t->owner != INVALID_COMPANY && t->owner != cs->client_playas) {
			CV_ClientMessage(MSG_NBZ_TOWN2, cs->client_id);
			return false;
		}
	}
	if ((cmd == CMD_CLEAR_AREA && _m[cp->tile].m1 == cs->client_playas && cp->p1 == cp->tile)) {
		return true;
	}
	OrthogonalTileArea area = OrthogonalTileArea(cp->tile, cp->tile);
	bool area_command = CV_IsAreaCommand(&area, cp);

	Company *c;
	FOR_ALL_COMPANIES(c) {
		if (c->town_owned != NULL && c->town_id != INVALID_TOWN && c->index != cs->client_playas) {
			if (cmd == CMD_BUILD_RAILROAD_TRACK ||
				cmd == CMD_BUILD_RAIL_STATION ||
				cmd == CMD_LANDSCAPE_CLEAR ||
				cmd == CMD_BUILD_BRIDGE ||
				cmd == CMD_BUILD_TUNNEL ||
				cmd == CMD_BUILD_LONG_ROAD ||
				cmd == CMD_CLEAR_AREA ||
				cmd == CMD_BUILD_CANAL ||
				cmd == CMD_LEVEL_LAND ||
				cmd == CMD_PLANT_TREE ||
				cmd == CMD_BUILD_SINGLE_RAIL ||
				cmd == CMD_BUILD_TRAIN_DEPOT ||
				cmd == CMD_TERRAFORM_LAND ||
				(cmd == CMD_BUILD_OBJECT && ((ObjectType)GB(cp->p1, 0, 8)) ==  OBJECT_OWNED_LAND) ||
				cmd == CMD_BUILD_ROAD_STOP ||
				cmd == CMD_BUILD_ROAD ||
				cmd == CMD_BUILD_ROAD_DEPOT ||
				cmd == CMD_BUILD_DOCK ||
				cmd == CMD_BUILD_SHIP_DEPOT ||
				cmd == CMD_BUILD_BUOY ||
				cmd == CMD_BUILD_INDUSTRY ||
				(cmd == CMD_BUILD_OBJECT && ((ObjectType)GB(cp->p1, 0, 8)) ==  OBJECT_HQ) ||
				cmd == CMD_PLACE_SIGN ||
				cmd == CMD_BUILD_CANAL ||
				cmd == CMD_BUILD_LOCK)
			{
				Town *t = c->town_owned;
				//DistMax <= SQRT(zone_radius) + borders => (DistMax - borders)^2 => zone_radius
				uint distmax = (uint)max((int)(DistanceMax(t->xy, cp->tile) - _settings_client.network.cb_town_tiles_protection), 0);
				if (distmax * distmax <= t->cache.squared_town_zone_radius[0]) {
					CV_ClientMessage(MSG_NBZ_TOWN2, cs->client_id);
					return false;
				}
			}
			if (area_command) {
				Town *t = c->town_owned;
				uint plusxy = IntSqrt(t->cache.squared_town_zone_radius[0]) + _settings_client.network.cb_town_tiles_protection;
				int x1 = TileX(t->xy) - plusxy;
				int y1 = TileY(t->xy) - plusxy;
				x1 = max(1, x1);
				y1 = max(1, y1);
				uint x2 = TileX(t->xy) + plusxy;
				uint y2 = TileY(t->xy) + plusxy;
				x2 = min(MapSizeX() - 2, x2);
				y2 = min(MapSizeY() - 2, y2);
				OrthogonalTileArea town(TileXY(x1, y1), TileXY(x2, y2));
				if (area.Intersects(town)) {
					CV_ClientMessage(MSG_NBZ_TOWN, cs->client_id);
					return false;
				}
			}
		}
	}
	return true;
}

bool CV_Precommand(CommandPacket *cp, const NetworkClientInfo *ci)
//this is done before a command is processed by the server. Used to interrupt.
{
	byte cmd = (cp->cmd & CMD_ID_MASK);
	Company *c = Company::GetIfValid(ci->client_playas);

	//company checks
	if(c != NULL){
		//sanity check, EXPERIMENTAL, to check whether company is used for illegal clearing and terraforming
		if(cmd == CMD_LANDSCAPE_CLEAR || cmd == CMD_CLEAR_AREA || cmd == CMD_LEVEL_LAND || cmd == CMD_TERRAFORM_LAND)
		{
			c->cmd_bad++;
		}
		else c->cmd_good++;

		//check for company HQ built first
		if (_settings_client.network.cb_hq_first
			&& _citybuilder && !(cmd == CMD_BUILD_OBJECT && GB(cp->p1, 0, 8) == OBJECT_HQ)
			&& cmd != CMD_COMPANY_CTRL
			&& cmd != CMD_CHANGE_SETTING
			&& cmd != CMD_CHANGE_COMPANY_SETTING)
		{
			if (c->location_of_HQ == INVALID_TILE) {
				CV_ClientMessage(MSG_HQ_FIRST, ci->client_id);
				return false;
			}
		}

		/* Check if company is locked */
		if (c->locked && ci->client_playas != COMPANY_SPECTATOR && ci->client_playas != COMPANY_NEW_COMPANY) {
			CV_ClientMessage(MSG_LOCKED, ci->client_id);
			return false;
		}

		// Airport Check
		if (cmd == CMD_BUILD_AIRPORT && _settings_client.network.max_airport > 0
			&& c->infrastructure.airport >= _settings_client.network.max_airport)
		{
			CV_ClientMessage(MSG_MAX_AIRPORTS, ci->client_id);
			return false;
		}

		//sell check, disable sell check after x years
		if ((cmd == CMD_SELL_VEHICLE || cmd == CMD_DEPOT_SELL_ALL_VEHICLES)
			&& _settings_client.network.disable_sell_check > 0
				&& (_cur_year - c->inaugurated_year <= _settings_client.network.disable_sell_check))
		{
			if (cmd == CMD_SELL_VEHICLE) {
				if (!CV_AllowSellVehicle(cp->tile, cp->p1)) {
					CV_ClientMessage(MSG_SELL_CHECK, ci->client_id);
					return false;
				}
			}
			if (cmd == CMD_DEPOT_SELL_ALL_VEHICLES) {
				VehicleList list;
				VehicleType vehicle_type = Extract<VehicleType, 0, 3>(cp->p1);
				BuildDepotVehicleList(vehicle_type, cp->tile, &list, &list);
				for (uint i = 0; i < list.Length(); i++) {
					uint p1 = list[i]->index;
					if (!CV_AllowSellVehicle(cp->tile, SB(p1, 20, 12, 1))) {
						CV_ClientMessage(MSG_SELL_CHECK, ci->client_id);
						return false;
					}
				}
			}
		}

		//disable land buy
		if(cmd == CMD_BUILD_OBJECT && _settings_client.network.max_owned_land >= 0 && ((ObjectType)GB(cp->p1, 0, 8)) == OBJECT_OWNED_LAND){
			if(_settings_client.network.max_owned_land == 0){
				CV_ClientMessage(MSG_NO_LAND, ci->client_id);
				return false;
			}
			else if (c->owned_land >= _settings_client.network.max_owned_land){
				CV_ClientMessage(MSG_LAND_LIMIT, ci->client_id);
				return false;
			}
			else{
				c->owned_land++;
			}
		}

		//reset town name on president name change
		if(cmd == CMD_RENAME_PRESIDENT && _citybuilder){
			c->oldpop = 0;
		}
	} // /company

	// Check if company has no password => locked
	if (cmd != CMD_COMPANY_CTRL && cmd != CMD_SET_AUTOREPLACE && _settings_client.network.password_mandatory
		&& StrEmpty(_network_company_states[ci->client_playas].password))
	{
		CV_ClientMessage(MSG_PW_LOCK, ci->client_id); //Company is locked until you set a password
		return false;
	}

	//dont build more than one per town - water tower and bank(players)
	if (cmd == CMD_BUILD_INDUSTRY && _settings_game.economy.multiple_industry_per_town && _settings_client.network.max_one_bank_in_town) {
		IndustryType it = GB(cp->p1, 0, 8);
		if (it < NUM_INDUSTRYTYPES) {
			const IndustrySpec *indspec = GetIndustrySpec(it);
			if (indspec->name == STR_INDUSTRY_NAME_BANK || indspec->name == STR_INDUSTRY_NAME_WATER_TOWER || indspec->name == STR_INDUSTRY_NAME_BANK_TROPIC_ARCTIC) {
				const Industry *i;
				Town *t;
				t = ClosestTownFromTile(cp->tile, UINT_MAX);
				FOR_ALL_INDUSTRIES(i) {
					if (i->town == t && i->type == (byte)it) {
						return false;
					}
				}
			}
		}
	}
	//resetme ban - new company
	if (cmd == CMD_COMPANY_CTRL && _settings_client.network.allow_resetme && _settings_client.network.resetme_ban) {
		uint specSeconds = DB_SpectatorSeconds(CV_GetClientIP(ci->client_id));
		if(specSeconds > 0){
			CV_ClientMessage(MSG_RESETME_BAN, ci->client_id, "T", specSeconds);
			return false;
		}
	}
	// NA player, Player nicks cant start new company
	if (cmd == CMD_COMPANY_CTRL && (strncmp(ci->client_name, "Player", 6) == 0 || strncmp(ci->client_name, "NA Player", 9) == 0)) {
		CV_ClientMessage(MSG_CHANGE_NAME, ci->client_id);
		return false;
	}
	//disable canals
	if (_settings_client.network.disable_canals && (cmd == CMD_BUILD_CANAL || cmd == CMD_BUILD_LOCK || (cmd == CMD_BUILD_BRIDGE && Extract<TransportType, 15, 2>(cp->p2) == TRANSPORT_WATER))) {
		CV_ClientMessage(MSG_CANALS, ci->client_id);
		return false;
	}

	//docks close
	if (cmd == CMD_BUILD_DOCK && _settings_client.network.docks_distance != 0) {
		uint plusxy = (uint)_settings_client.network.docks_distance;
		int x1 = TileX(cp->tile) - plusxy;
		int y1 = TileY(cp->tile) - plusxy;
		x1 = max(1, x1);
		y1 = max(1, y1);
		uint x2 = TileX(cp->tile) + plusxy;
		uint y2 = TileY(cp->tile) + plusxy;

		x2 = min(MapSizeX() - 2, x2);
		y2 = min(MapSizeY() - 2, y2);

		OrthogonalTileArea area(TileXY(x1, y1), TileXY(x2, y2));

		TILE_AREA_LOOP(tile, area) {
			if ((IsTileType(tile, MP_STATION) && IsDock(tile)) && (_m[tile].m1 == ci->client_playas)) {
				CV_ClientMessage(MSG_DOCK, ci->client_id);
				return false;
			}
		}
	}

	if (_settings_client.network.cv_max_houses > 0 && cmd == CMD_CLEAR_AREA) { //houses
		if (!CV_CheckHouses(cp, ci)) return false;
	}

	//claim a town
	if (_citybuilder && cmd == CMD_BUILD_OBJECT && GB(cp->p1, 0, 8) == OBJECT_HQ) {
		if (!CB_ClaimTown(cp, ci)) {
			return false;
		}
	}
	//buy company
	if (cmd == CMD_BUY_COMPANY && !_settings_client.network.buy_company) {
		CV_ClientMessage(MSG_SHARES_DIS, ci->client_id);
		return false;
	}
	//cb town signs
	if (cmd == CMD_RENAME_SIGN && _settings_client.network.goal == CITYBUILDER) {
		Town *t;
		FOR_ALL_TOWNS(t) {
			Sign *si = Sign::GetIfValid(cp->p1);
			if (si != NULL) {
				TileIndex ti = TileXY(si->x / 16, si->y / 16);
				if (ti == t->xy && t->larger_town) {
					return false;
				}
			}
		}
	}
	//private factories signs
	if (cmd == CMD_RENAME_SIGN && _settings_client.network.private_factories) {
		Sign *s = Sign::GetIfValid(cp->p1);
		if (s != NULL) {
			Industry *i;
			TileIndex ti = TileXY(s->x / 16, s->y / 16);
			FOR_ALL_INDUSTRIES(i) {
				if (i->location.tile == ti) {
					return false;
				}
			}
		}
	}
	//private factories signs
	if (cmd == CMD_PLACE_SIGN && _settings_client.network.private_factories) {
		Industry *i;
		FOR_ALL_INDUSTRIES(i) {
			if (i->location.tile == cp->tile) {
				return false;
			}
		}
	}
	//private factories check stations
	if ((_settings_client.network.private_factories || _settings_client.network.first_station_protection)
		&& ((cmd == CMD_BUILD_RAIL_STATION) || (cmd == CMD_BUILD_ROAD_STOP)
			|| (cmd == CMD_BUILD_DOCK) || (cmd == CMD_BUILD_AIRPORT))
		)
	{
		if (!CV_CheckPrivateFactoryArea(cp, ci)) {
			return false;
		}
	}
	//citybuilder town actions
	if (_citybuilder) {
		if (!CV_CheckPrivateTownArea(cp, ci)) {
			return false;
		}

	}

	/*if(cmd == CMD_COMPANY_CTRL && ci->player_id == 0){
		CV_ClientMessage("You have to be logged in to create a company", ci->client_id);
		return false;
	}*/

	//do not use - it works, but when NewCompany CMD is executed from lobby, clients join and his join progress gui windows stays visible (until delete button hit)
	/*if(cmd == CMD_COMPANY_CTRL && (_settings_client.network.no_new_company_last_year && _settings_client.network.game_length_years != 0
			&& _cur_year - _settings_game.game_creation.starting_year == _settings_client.network.game_length_years - _settings_client.network.no_new_company_last_year) )
	{
		CV_ClientMessage("No new companies last hour", ci->client_id);
		return false;
	}*/
	if(cmd == CMD_RENAME_SIGN) {
		IRC_bot_sign(cp->p1, cp->text, cp->tile);
	}

	return true;
}

//----------mod----------------------------------------------------
void CV_Clients(int from_id)
{
	int lastact;
	char clastact[32];
	char clientIP[64];
	char clientIPshow[64];
	char msg[1024];
	bool isAdmin = DB_IsAdmin(from_id);
	bool isMod = DB_IsModerator(from_id);
	std::string role = "";
	NetworkClientSocket *cs;
	FOR_ALL_CLIENT_SOCKETS(cs) {
		NetworkClientInfo *ci = cs->GetInfo();
		if (ci == NULL) continue;
		if (ci->client_id == CLIENT_ID_SERVER) continue; //server

		if (DB_IsAdmin(ci->client_id)) role = "ADMIN";
		else if (DB_IsModerator(ci->client_id)) role = "MODERATOR";
		else if (ci->player_id > 0) role = "CLIENT";
		else role = "PLAYER";

		const Company *c = Company::GetIfValid(ci->client_playas);
		byte colour = (c != NULL ? c->colour : 255);

		lastact = _date - ci->last_activity;

		if(lastact > 53){ //2.25s = day => 120s = 53 days
			seprintf(clastact, lastof(clastact), " AFK: %i minutes", (int)(lastact / 27));
		}
		else clastact[0] = '\0';

		if(isAdmin || isMod){
			seprintf(clientIP, lastof(clientIP), "%s", cs->GetClientIP());
			seprintf(clientIPshow, lastof(clientIPshow), "IP: %s, ", clientIP);
		}
		else{
			clientIP[0] = '\0';
			clientIPshow[0] = '\0';
		}
		//                            id name <col> country      cid  IP role    act lastact
		seprintf(msg, lastof(msg), "#%1d : '%s'<%s>%s, company: #%1d, %s<%s>, ACT: %u%s",
			ci->client_id, //id
			ci->client_name, //name
			CV_GetColour(colour).c_str(), //comapny colour
			(isAdmin || isMod) ? DB_GetClientCountry(clientIP).c_str() : "", //country
			ci->client_playas + (c != NULL ? 1 : 0), //company id
			clientIPshow, //ip
			role.c_str(), //user role
			ci->player_activity, //activity
			clastact //last activity
		);
		CV_ClientMessage(msg, from_id);
	}
}

//----------/mod----------------------------------------------------
int CV_ActiveCompanyCount()
{
	int count = 0;
	const Company *c;
	FOR_ALL_COMPANIES(c){
		count++;
	}
	return count;
}

void CV_MakeNewGame()
{ //next game settings  //timetable
	// Connect the bot if not already
	if(_settings_client.network.irc){
		if (!bot.GetConnected()) {
			bot.startrequest = true;
		}
	}
	else bot.ircstate = IRCBOT_DISABLED;

	IConsolePrint(CC_DEFAULT, "new seed!");
	_settings_newgame.game_creation.generation_seed = GENERATE_NEW_SEED;

	_no_build_zone.clear(); /* priv factories */
	//DB_ClearOldLogs(); //dony by cron
	DB_LoadNewGame();
	IConsolePrint(CC_DEFAULT, "Loading DB Messages");
	DB_LoadAllMessage();
	if(_game_runs == 0){
		DB_UpdateGameRuns(0); //set game runs on first run
	}

	_starts_paused = 0;
	_five_minutes_before_start_msg = false;  /* start msgs */
	_one_minute_before_start_msg = false;
	_ten_seconds_before_start_msg = false;
	_settings_client.network.max_companies = 0;
	_adminonly = false;
}

void CV_AfterMapGenerationOrLoad()
{
	if (_citybuilder) {
		DB_LoadCBreq(); //this has to be done after loading NewGRF in MakeNewGame() to load cargo names correctly
	}
	IConsoleCmdExec("pause");
	_game_end = -1;

	DB_InsertGame();
	if (HasBit(_settings_client.network.allow_save_replay, LSRGAMEINFO)){
		DB_LogGameInfo();
	}
	/*if (HasBit(_settings_client.network.allow_save_replay, LSRMAP)) { no need for start maps
		char msg[128];
		seprintf(msg, lastof(msg), "save save_replay/%u_begin", _game_id);
		IConsoleCmdExec(msg);
	}*/
}
//fill properties on load game
void CV_AfterMapLoad(){
	Town *t;
	FOR_ALL_TOWNS(t){
		CV_TownLoad(t);
	}

	Company *c;
	FOR_ALL_COMPANIES(c){
		CV_CompanyLoad(c);
	}

	Vehicle *v;
	FOR_ALL_VEHICLES(v){
		v->replaced = false;
		v->tile_from_depot = INVALID_TILE;
		v->profit_this_year_direct = v->profit_this_year;
		v->profit_last_year_direct = v->profit_last_year;
	}
}
//fill properties on new town or load
void CV_TownLoad(Town *t){
	t->owner = INVALID_COMPANY;
	t->owner_company = NULL;
	t->growing = false;
	t->growtype = 0;
	for (uint i = 0; i < NUM_CARGO ; i++) {
		t->cargo[i] = false;
		t->storage[i] = 0;
		t->act_cargo[i] = 0;
		t->new_act_cargo[i] = 0;
		t->total_act_cargo[i] = 0;
	}
	t->rebuilded_house_count = 0;
	for (uint i = 0; i < MAX_COMPANIES ; i++) {
		t->months_with_water[i] = 0;
		t->months_with_food[i] = 0;
		t->water_this_month[i] = false;
		t->food_this_month[i] = false;
	}
}
//fill properties on new company or load
void CV_CompanyLoad(Company *c){
	c->houses = 0;
	for (uint j = 0; j < NUM_CARGO; j++) {
		c->cargo_income[j] = 0;
		c->cargo_units[j] = 0;
	}
	c->income_air = 0;
	c->minigoal = 0;
	c->subsidies_count = 0;
	c->factories_count = 0;
	c->raw_industry_count = 0;
	c->founded_town_count = 0;
	c->trees = 0;
	c->income_steam = 0;
	c->income_diesel = 0;
	c->last_year_goal_value = 0;
	c->crashed_planes = 0;
	c->crashed_rvs = 0;
	c->crashed_trains = 0;
	c->station_count = 0;
	c->train_count = 0;
	c->first_station = INVALID_STATION;
	c->accept_money = false;
	c->oldpop = 0;
	c->exclude_rank = false;
	c->idcompany = 0;
	c->client_owner = INVALID_CLIENT_ID; //player id for none
	c->resetme = false;
	c->owned_land = 0;
	c->max_players_at_once = 1;
	c->goal_value_current = 0;
	c->locked = false;
	c->saved = 0;
	c->realtime_start = (uint)time(0);
	c->cmd_good = 0;
	c->cmd_bad = 0;

	for (uint i = 0; i < NUM_INDUSTRYTYPES; i++) {
		for (uint j = 0; j < 50; j++) {
			c->industry_count[i][j] = 0;
		}
	}
	c->double_income_years = 0;
	c->town_id = INVALID_TOWN;
	c->town_owned = NULL;

	if(_citybuilder && c->location_of_HQ != INVALID_TILE){
		Town *t = CalcClosestTownFromTile(c->location_of_HQ);
		if(t != NULL){
			c->town_id = t->index;
			t->owner = c->index;
			c->town_owned = t;
			t->owner_company = c;
		}
	}
}

int CV_GetClientCount(CompanyID company)
{
	const NetworkClientInfo *ci;
	int count = 0;
	FOR_ALL_CLIENT_INFOS(ci) {
		if (ci->client_playas == company) count++;
	}
	return count;
}
//update max client number at one time for each company for point calculation purpose
void CV_UpdateCompanyClientCount()
{
	uint8 CompanyClients[MAX_COMPANIES] = {};
	const NetworkClientInfo *ci;
	FOR_ALL_CLIENT_INFOS(ci) {
		if(ci->client_playas < MAX_COMPANIES && ci->client_playas >= COMPANY_FIRST){
			CompanyClients[ci->client_playas]++;
		}
	}

	Company *c;
	FOR_ALL_COMPANIES(c){
		c->max_players_at_once = max(c->max_players_at_once, CompanyClients[c->index]);
	}
}

void CB_ResetCompanyStuff(CompanyID company)
{
	Company *c = Company::GetIfValid(company);
	if(c == NULL) return;
	DB_DeleteClientGame(c->index);
	if (_citybuilder) {
		Town *t = c->town_owned;
		if (t != NULL) {
			CB_ResetClaimedTown(t, c->index);
		}
		c->town_owned = NULL;
	}
	if (_settings_client.network.private_factories) {
		Sign *ss;
		FOR_ALL_SIGNS(ss) {
			if (ss->owner == c->index) {
				CB_RemoveSign(ss->index, c->index);
			}
		}
		std::vector<Nobuildzone>::iterator iter = _no_build_zone.begin();
		while (iter != _no_build_zone.end()) {
			Nobuildzone nz = *iter;
			if (nz.owner == c->index) {
				iter = _no_build_zone.erase(iter);
			}
			else {
				++iter;
			}
		}
	}
}
//send CB cargo requirements to novapolis client via chat, sends also only admin activation, when asked to
void CV_SyncCB(int from_id, bool admin){
	//if(_settings_client.network.goal != CITYBUILDER) return false;
	//if(!_citybuilder) return false;
	bool isModerator = (DB_IsAdmin(from_id) || DB_IsModerator(from_id));
	if(!isModerator && (!_citybuilder || admin)) return;
	char data[256] = "synccbclient"; //max 14 + 6*32
	uint pos = 12;
	byte tmp;

	data[pos++] = isModerator ? 'A' : 'N';

	if(_citybuilder && !admin){
		tmp = _settings_client.network.cb_distance_check;
		data[pos++] = tmp == 0 ? 0xFF : tmp;
		tmp = _settings_client.network.town_storage;
		data[pos++] = tmp == 0 ? 0xFF : tmp;

		uint req, from, decay;
		for(CargoID cargo = 0; cargo < NUM_CARGO; cargo++){
			req = CB_GetCargoReq(cargo);
			if(req == 0) continue;
			from = CB_GetCargoReqFrom(cargo);
			decay = CB_GetCargoDecay(cargo);

			tmp = cargo;
			data[pos++] = tmp == 0 ? 0xFF : tmp;

			tmp = GB(req, 0, 8);
			data[pos++] = tmp == 0 ? 0xFF : tmp;
			tmp = GB(req, 8, 8);
			data[pos++] = tmp == 0 ? 0xFF : tmp;

			tmp = GB(from, 0, 8);
			data[pos++] = tmp == 0 ? 0xFF : tmp;
			tmp = GB(from, 8, 8);
			data[pos++] = tmp == 0 ? 0xFF : tmp;

			tmp = GB(decay, 0, 8);
			data[pos++] = tmp == 0 ? 0xFF : tmp;
		}
	}
	data[pos++] = '\0';
	CV_ClientMessage(data, from_id);
}

// CHAT COMMANDS
DEF_CHAT_CMD(chat_help)
{
	DB_LoadMsgs(from_id, OTTD_HELP);
	return false;
}

DEF_CHAT_CMD(chat_commands)
{
	static std::string commands = "";
	static std::string mcommands = "";
	static std::string acommands = "";

	if(commands.empty()){
		DEBUG(console, 0, "fill list");
		commands = "Commands: ";
		mcommands = "Moderator Commands: ";
		acommands = "Admin Commands: ";

		std::list<std::string> list;
		std::list<std::string> mlist;
		std::list<std::string> alist;
		std::list<std::string>::iterator it;
		bool first = true;
		ChatElement ChatElt;

		for(ChatElt = ChatCmdList.begin(); ChatElt != ChatCmdList.end(); ++ChatElt) {
			if((ChatElt->second)->hidden) continue;
			if((ChatElt->second)->role == RID_MOD){
				mlist.push_back((std::string)ChatElt->first);
			}
			else if((ChatElt->second)->role == RID_ADMIN){
				alist.push_back((std::string)ChatElt->first);
			}
			else {
				list.push_back((std::string)ChatElt->first);
			}
		}
		list.sort();
		mlist.sort();
		alist.sort();

		for(it = list.begin(); it != list.end(); ++it){
			if (first) commands.append("!");
			else commands.append(", !");
			commands.append(*it);
			first = false;
		}
		first = true;
		for(it = mlist.begin(); it != mlist.end(); ++it){
			if (first) mcommands.append("!");
			else mcommands.append(", !");
			mcommands.append(*it);
			first = false;
		}
		first = true;
		for(it = alist.begin(); it != alist.end(); ++it){
			if (first) acommands.append("!");
			else acommands.append(", !");
			acommands.append(*it);
			first = false;
		}
	}

	CV_ClientMessage(commands.c_str(), from_id);
	if(DB_IsModerator(from_id)){
		CV_ClientMessage(mcommands.c_str(), from_id);
	}
	if(DB_IsAdmin(from_id)){
		CV_ClientMessage(acommands.c_str(), from_id);
	}
	return false;
}

DEF_CHAT_CMD(chat_admin)
{
// usage : admin <reason>
	if (argc >= 2) {
		if (bot.GetConnected() && ci->client_id != CLIENT_ID_SERVER) {
			std::string temp = "";
			std::string colour = "";
			std::string message = "";
			const Company *c = Company::GetIfValid(ci->client_playas);
			if(c != NULL) colour = IRC_GetColour(c->colour);
			else colour = "SPECTATOR";

			temp.append(ci->client_name).append("><").append(colour);
			int iarg = 1;
			while (iarg < argc) {
				message.append(argv[iarg++]).append(" ");
			}

			bot.Notice(temp, message);
			CV_SaveGameWithDate(1);

			DB_LogMod("NOTE", ci, 0, "", message.c_str());
			CV_BroadcastMessage(MSG_ADMIN_CALLED_PUB, "s", ci->client_name);
		}
		return false;
	}
	CV_ClientMessage(MSG_ADMIN_HELP, from_id);
	return false;
}

DEF_CHAT_CMD(chat_resetme)
{
	if (_settings_client.network.allow_resetme) {
		CV_Reset(ci->client_id, ci->client_playas, true);
	}
	return false;
}

DEF_CHAT_CMD(chat_hint)
{
	if (_settings_client.network.goal == CITYBUILDER) {
		CV_ClientMessage(MSG_TOWN_TILERANGE, from_id, "i", _settings_client.network.cb_distance_check);
		if (_settings_game.game_creation.landscape == LT_TROPIC) {
			CV_ClientMessage(MSG_SUPPLY_FW, from_id);
		}
		else if (_settings_game.game_creation.landscape == LT_ARCTIC) {
			CV_ClientMessage(MSG_SUPPLY_FOOD, from_id);
		}
	}
	if(_citybuilder){
		DB_LoadMsgs(from_id, OTTD_CB_HINT);
		CB_Hint(from_id);
	}
	return false;
}

DEF_CHAT_CMD(chat_rules)
{
	int from = from_id;
	if(argc >= 2 && DB_IsAdmin(from)) from = 0;
	DB_LoadMsgs(from, OTTD_RULES);
	return false;
}

DEF_CHAT_CMD(chat_ads)
{
	DB_LoadMsgs(from_id, OTTD_AD);
	return false;
}

DEF_CHAT_CMD(chat_timeleft)
{
	CV_PrintTimeLeft(from_id);
	return false;
}

DEF_CHAT_CMD(chat_goal)
{
	CV_Goal_Message(from_id);

	int msgid1 = MSG_EMPTY; //empty strings
	int msgid2 = MSG_EMPTY;
	int msgid3 = MSG_EMPTY;
	if(_cv_game_mode > 0){
		if(HasBit(_cv_game_mode, 0)) msgid1 = MSG_BLITZ; //blitz
		if(HasBit(_cv_game_mode, 1)) msgid2 = MSG_ECS; //ecs
		if(HasBit(_cv_game_mode, 2)) msgid2 = MSG_FIRS; //firs
		if(HasBit(_cv_game_mode, 3)) msgid3 = MSG_SPECIAL; //special
		if(HasBit(_cv_game_mode, 4)) msgid2 = MSG_YETI; //yeti
		CV_ClientMessage(MSG_GAME_MODES, from_id, "mmm", msgid2, msgid3, msgid1);
	}
	return false;
}

DEF_CHAT_CMD(chatadmin_nbz)
{
	for(uint i = 0; i < _no_build_zone.size(); i++) {
		char msg[1024];
		seprintf(msg, lastof(msg), "x: %u, y:%u, h: %u, w: %u, o: %i", TileX(_no_build_zone[i].area.tile), TileY(_no_build_zone[i].area.tile), _no_build_zone[i].area.h, _no_build_zone[i].area.w, (int)_no_build_zone[i].owner);
		CV_ClientMessage(msg, from_id);
	}
	return false;
}

DEF_CHAT_CMD(chat_town)
{
	// Syntax : town [<cid>]
	// Check if goal is citybuilder
	if (_settings_client.network.goal == CITYBUILDER) {
		//when !town is called, days in month has to be set month back, as we always ask for previous month
		CB_UpdateDaysThisMonth( (_cur_month == 0) ? 12 : (_cur_month - 1));
		// with no arg
		if ((argc == 1) && !from_irc) {
			CB_SendCityGrowthInfo(DESTTYPE_CLIENT, from_id, ci->client_playas);
		}
		else {
			// command has 1 arg (or more...)
			long int companyid = strtol (argv[1], NULL, 10);
			CB_SendCityGrowthInfo(DESTTYPE_CLIENT, from_id, (CompanyID)(companyid - 1));
		}
		CB_UpdateDaysThisMonth(_cur_month); //set back
	}
	return false;
}

DEF_CHAT_CMD(chat_login)
{
	// Syntax : login <name> <password>
	if ( (argc == 3)
		&& ( strlen(argv[1]) > 0 && strlen(argv[1]) <= 25 )
		&& ( strlen(argv[2]) > 0 && strlen(argv[2]) <= 32 ) )
	{
		CV_Login(from_id, argv[1], argv[2]);
	}
	else {
		CV_ClientMessage(MSG_LOGIN_USE, from_id);
	}
	return false;
}

DEF_CHAT_CMD(chat_clients)
{
	CV_Clients(from_id);
	return false;
}

DEF_CHAT_CMD(chat_register)
{
	if (ci != NULL) {
		if (!_settings_client.network.allow_register) {
			CV_ClientMessage(MSG_WEBREG, from_id);
			CV_ClientMessage(MSG_WEBSITE, from_id);
			return false;
		}
		else if (!ci->player_id) {
			if (argc == 2) {
				if (strlen(argv[1]) > 0 && strlen(argv[1]) <= 32) {
					if (strncmp(ci->client_name, "Player", 6) == 0 || strncmp(ci->client_name, "NA Player", 9) == 0) {
						CV_ClientMessage(MSG_NICK_BAD, from_id);
						return false;
					}
					DB_Register(ci->client_name, argv[1]);
					CV_Login(ci->client_id, ci->client_name, argv[1], true);
				}
				else {
					CV_ClientMessage(MSG_REGISTER_USE, from_id);
				}
			}
			else {
				CV_ClientMessage(MSG_REGISTER_USE, from_id);
			}
		}
		else {
			CV_ClientMessage(MSG_LOGGED_ALREADY, from_id);
		}
	}
	return false;
}

DEF_CHAT_CMD(chat_info)
{
	if (_settings_client.network.use_timetable) {
		CV_PrintGameInfoTimes(from_id);
	}
	return false;
}


DEF_CHAT_CMD(chat_name)
{
	if (argc >= 2) {
		if (strlen(argv[1]) > 0 && strlen(argv[1]) <= NETWORK_CLIENT_NAME_LENGTH) {
			if(argc == 3 && DB_IsAdmin(from_id)){
				ClientID ci2id = (ClientID)strtol(argv[2], NULL, 10);
				if(ci2id <= CLIENT_ID_SERVER) return false; //don't change server name
				NetworkClientInfo *ci2 = NetworkClientInfo::GetByClientID(ci2id);
				if(ci2 != NULL){
					CV_ChangeName(ci2, argv[1]);
				}
			}
			else if(!from_irc){
				CV_ChangeName(ci, argv[1]);
			}
		}
	}
	return false;
}

DEF_CHAT_CMD(chat_minigoal)
{
	if (argc == 2 && DB_IsAdmin(from_id)) {
		long int cid = strtol(argv[1], NULL, 10);
		// Check arg value
		if (cid > CLIENT_ID_SERVER && cid < INVALID_COMPANY) {
			CV_MiniGoals(ci->client_id, (int)cid);
		}
		return false;
	}
	CV_MiniGoals(ci->client_id);
	return false;
}

DEF_CHAT_CMD(chatadmin_delete)
{
// Syntax : delete <quest_id>

	// Check for arg
	if (argc == 2) {
		long int id = strtol(argv[1], NULL, 10);
		// Check arg value
		if (id > 0) {
			// Check if client is logged
			if (ci->player_id > 0) {
				if (DB_DeleteMinigoalResult(ci->player_id, (uint)id)) {
					CV_ClientMessage(MSG_QUEST_REMOVED, from_id);
				}
				else {
					CV_ClientMessage(MSG_NO_DELETE, from_id);
				}
				return false;
			}
			else {
				// Client was not logged in
				CV_ClientMessage(MSG_LOGGED_NOT, from_id);
				return false;
			}
		}
	}
	// syntax problem
	CV_ClientMessage(MSG_DELETE_HELP, from_id);
	return false;
}

DEF_CHAT_CMD(chat_me)
{
	CV_Me(from_id);
	return false;
}

DEF_CHAT_CMD(chat_rank)
{
	if (argc == 1) {
		CV_Rank(from_id, 10, 0);
	}
	else {
		long int rankfrom = strtol (argv[1], NULL, 10);
		if(rankfrom < 1) rankfrom = 1;
		CV_Rank(from_id, 10, rankfrom - 1);
	}
	return false;
}

DEF_CHAT_CMD(chat_goalhelp)
{
	DB_PrintGoalCommands(from_id); //"Goal help: !goal, !cv, !income, !cargo, !cbv, !balance, !map"
	return false;
}

DEF_CHAT_CMD(chat_cargohelp)
{
	const CargoSpec *cs;
	std::string temp = "";
	bool first = true;
	FOR_ALL_CARGOSPECS(cs) {
		char name[128];
		GetString(name, cs->name, lastof(name));
		if (!first) temp.append(", ");
		temp.append("!").append(name);
		first = false;
	}
	CV_ClientMessage(temp.c_str(), from_id);//"cargo commands: !Passagers, !Mail, !Coal, ..."
	return false;
}

DEF_CHAT_CMD(chat_saveme)
{
	Company *c = Company::GetIfValid(ci->client_playas);

	if (c != NULL && (_settings_client.network.saveme == 0 || CV_CalculateCompanyGoalValue(c, CV) > 100000)) {
		c->saved = _settings_client.network.saveme;	 //autoremove ++
		if(_settings_client.network.saveme < 255){
			CV_ClientMessage(MSG_SAVEME, from_id, "u", _settings_client.network.autoclean_protected + _settings_client.network.saveme);
		}
		else CV_ClientMessage(MSG_SAVED_FROM, from_id);

		if (ci->player_id != 0) {
			DB_AddUpdateClientGame(ci, ci->client_playas); //points
			CV_ClientMessage(MSG_SAVED, from_id);
		}
		else {
			CV_ClientMessage(MSG_NOTSAVED, from_id);
		}
	}
	else {
		CV_ClientMessage(MSG_SAVEME_CHECK, from_id);
	}
	return false;
}

DEF_CHAT_CMD(chat_maprestart)
{
	/*if(_game_end != -1) return;
	bool newgame = false;
	bool timetable = _settings_client.network.use_timetable;
	//before launch or unpaused goal based game
	if (!_next_game_msg) { //game has not started yet
		if(timetable && (_start_time - time(0) < 30)){
			CV_ClientMessage(MSG_MAPRES_LATE, from_id);
		}
		else if(!timetable){
			newgame = true;
		}
		else {
			newgame = true;
		}
	}
	//running game
	else {
		if(timetable){
			CV_ClientMessage(MSG_MAPRES_TIMETABLE, from_id);
		}
		else if(_pause_mode != 0){ //before GS unpause
			newgame = true;
		}
		else if((_settings_client.network.game_length_years != 0 &&
			&& (_cur_year - _settings_game.game_creation.starting_year >= (_settings_client.network.game_length_years / 2))
		{
			if(ActiveCompanyCount() > 0){
				CV_ClientMessage(MSG_MAPRES_COMP, from_id);
			}
			else {
				newgame = true;
			}
		}
		else {
			CV_ClientMessage(MSG_MAPRES_HALF, from_id);
		}
	}
	if(newgame){
		CV_BroadcastMessage(MSG_MAPRES_DO, "s", ci->client_name);
		CV_SetEnd();
	}*/
	return false;
}

DEF_CHAT_CMD(chat_score)
{
	CV_SendScore(DESTTYPE_CLIENT, from_id, _settings_client.network.goal, _settings_client.network.subgoal);
	return false;
}

DEF_CHAT_CMD(chat_avg)
{
	if (_settings_client.network.game_length_years != 0) {
		CV_ShowTargetMessage(from_id);
	}
	return false;
}

DEF_CHAT_CMD(chat_best)
{
	DB_BestList(from_id);
	return false;
}

DEF_CHAT_CMD(chatmod_ban)
{
	// Syntax : ban <client_id> <days> <why>
	// argc must be 4
	// argv[0] : ban
	// argv[1] : client_id
	// argv[2] : days
	// argv[3] : why
	// argv[3..] : why and why, and why

	if (argc >= 4) {
		// Transform some parameters
		int iClientID = (int)strtol (argv[1], NULL, 10);

		NetworkClientInfo *ciToBan = NetworkClientInfo::GetByClientID((ClientID)iClientID);
		int idays = min((int)strtol (argv[2], NULL, 10), 8192);

		if (!ciToBan || ciToBan->client_id == CLIENT_ID_SERVER){ // dont ban CB server company OR self
			CV_ClientMessage(MSG_DENIED, from_id);
			return false;
		}
		// Check for a self ban (stupid mod ?)
		if (!from_irc) {
			if (ciToBan->client_id == ci->client_id) {
				CV_ClientMessage(MSG_BAN_STUPID, from_id);
				return false;
			}
		}
		if (DB_IsAdmin(ciToBan->client_id)){ //dont ban admin
			CV_ClientMessage(MSG_BAN_ADMIN, from_id);
			return false;
		}
		// Identify the moderator/admin.
		// MODNAME : (from_id == CLIENT_ID_IRC_ADMIN || from_id == CLIENT_ID_IRC_MOD)?_irc_name.c_str():ci->client_name

		// if we have days>0 and a reason why, then do the job
		// moderator can ban for 1 day max
		// admin can ban for any
		std::string why = argv[3];
		int iarg = 4;
		while (iarg < argc) {
			why.append(" ").append(argv[iarg++]);
		}

		std::string message = DB_LoadMessage(MSG_MOD_BAN, "sss", from_irc ? _irc_name.c_str() : ci->client_name, ciToBan->client_name, why.c_str());
		CV_BroadcastMessage(message.c_str());
		CV_SendIRC(message.c_str(), CLIENT_ID_SERVER, true, true);

		DB_LogMod("BAN", ciToBan, from_irc ? from_id : ci->player_id, from_irc ? _irc_name.c_str() : ci->client_name, why.c_str());

		const char * banip = CV_GetClientIP(ciToBan->client_id);

		CV_BanIP(
			banip,
			idays,
			from_irc ? _irc_name.c_str() : ci->client_name,
			why.c_str(),
			(ClientID)from_id
		);
	}
	else{
		CV_ClientMessage(MSG_BAN_HELP, from_id);
	}
	return false;
}

DEF_CHAT_CMD(chatmod_banip)
{
	// Syntax : ban <client_id> <days> <why>
	// argc must be 4
	// argv[0] : ban
	// argv[1] : ip (ipv4 only now)
	// argv[2] : days
	// argv[3] : why
	// argv[3..] : why and why, and why

	if (argc >= 4) {
		bool banok = false;
		const char * banip = argv[1];
		if(!CV_IsValidIP(banip)){
			//message
			return false;
		}

		int days = min((int)strtol (argv[2], NULL, 10), 8192);

		// if we have days>0 and a reason why, then do the job
		// moderator can ban for 1 day max
		// admin can ban for any
		std::string why = argv[3];
		int iarg = 4;
		while (iarg < argc) {
			why.append(" ").append(argv[iarg++]);
		}

		NetworkClientSocket *cs;
		FOR_ALL_CLIENT_SOCKETS(cs) {
			if (cs->client_address.IsInNetmask(const_cast<char *>(banip))) {
				NetworkClientInfo *ciToBan = NetworkClientInfo::GetByClientID(cs->client_id);

				if (!ciToBan || ciToBan->client_id == CLIENT_ID_SERVER){ // dont ban CB server company OR self
					CV_ClientMessage(MSG_DENIED, from_id);
					continue;
				}
				// Check for a self ban (stupid mod ?)
				if (!from_irc) {
					if (ciToBan->client_id == ci->client_id) {
						CV_ClientMessage(MSG_BAN_STUPID, from_id);
						continue;
					}
				}
				if (DB_IsAdmin(ciToBan->client_id)){ //dont ban admin
					CV_ClientMessage(MSG_BAN_ADMIN, from_id);
					continue;
				}
				banok = true;

				std::string message = DB_LoadMessage(MSG_MOD_BAN, "sss", from_irc ? _irc_name.c_str() : ci->client_name, ciToBan->client_name, why.c_str());
				CV_BroadcastMessage(message.c_str());
				CV_SendIRC(message.c_str(), CLIENT_ID_SERVER, true, true);

				DB_LogMod("BAN", ciToBan, from_irc ? from_id : ci->player_id, from_irc ? _irc_name.c_str() : ci->client_name, why.c_str());

				NetworkServerKickClient(cs->client_id);
			}
		}

		if(banok){
			DB_BanIP(banip, days, from_irc ? _irc_name.c_str() : ci->client_name, why.c_str());
		}
	}
	else{
		CV_ClientMessage(MSG_BAN_HELP, from_id);
	}
	return false;
}

DEF_CHAT_CMD(chatmod_kick)
{
// Syntax : kick <id_client>
// argv[0] : kick
// argv[1] : client_id
	if (argc >= 2) {
		// Get client_id from command
		long int li1 = strtol(argv[1], NULL, 10);
		ClientID client_id = (ClientID)li1;
		if (client_id < CLIENT_ID_FIRST) return false;  // Dont Kick Server
		NetworkClientInfo *ciToKick = NetworkClientInfo::GetByClientID(client_id);
		if (!ciToKick) return false;   // Dont Kick invalid client
		if (DB_IsAdmin(ciToKick->client_id)){ //dont kick admin
			CV_ClientMessage(MSG_KICK_ADMIN, from_id);
			return false;
		}
		// Check for a self kick (stupid mod ?)
		if (!from_irc) {
			if (ciToKick->client_id == ci->client_id) {
				CV_ClientMessage(MSG_KICK_STUPID, from_id);
				return false;
			}
		}

		client_id = ciToKick->client_id;
		CV_BroadcastMessage(MSG_MOD_KICK, "ss", from_irc ? _irc_name.c_str() : ci->client_name, ciToKick->client_name);
		CV_SendIRC(DB_LoadMessage(MSG_MOD_KICK, "ss", from_irc ? _irc_name.c_str() : ci->client_name, ciToKick->client_name).c_str(), CLIENT_ID_SERVER, true, true);

		DB_LogMod("KICK", ciToKick, from_irc ? from_id : ci->player_id, from_irc ? _irc_name.c_str() : ci->client_name);

		// Kick the guy
		NetworkServerKickClient(ciToKick->client_id);

		return false;
	}
	CV_ClientMessage(MSG_KICK_HELP, from_id);
	return false;
}

DEF_CHAT_CMD(chatmod_reset)
{
	// reset <who>
	if(_game_end >= 0) return false;
	if (argc == 2) {
		int companyid = (int)strtol(argv[1], NULL, 10) - 1; //minus one for real id

		if (Company::IsValidID(companyid) && !(companyid == 0 && _settings_client.network.goal == CITYBUILDER)) {
			char company_name[NETWORK_COMPANY_NAME_LENGTH] = "bugus";
			SetDParam(0, companyid);
			GetString(company_name, STR_COMPANY_NAME, lastof(company_name));

			DB_LogMod("RES", NULL, from_irc ? from_id : ci->player_id, from_irc ? _irc_name.c_str() : ci->client_name, company_name, companyid);
		}
		else{
			CV_ClientMessage(MSG_RESET_NO, from_id);
			return false;
		}

		CV_BroadcastMessage(MSG_MOD_RESET, "sc", from_irc ? _irc_name.c_str() : ci->client_name, companyid);
		CV_SendIRC(DB_LoadMessage(MSG_MOD_RESET, "sc", from_irc ? _irc_name.c_str() : ci->client_name, companyid).c_str(), CLIENT_ID_SERVER, true, true);

		CV_Reset(from_id, companyid);

		return false;
	}
	CV_ClientMessage(MSG_RESET_USE, from_id);
	return false;
}

DEF_CHAT_CMD(chatmod_modhelp)
{
	DB_LoadMsgs(from_id, OTTD_MOD_HELP);
	return false;
}

DEF_CHAT_CMD(chatmod_lockp)
{
	if (argc == 2) {
		CompanyID company_id = (CompanyID)(strtol(argv[1], NULL, 10) - 1); //minus one for real id
		Company *c = Company::GetIfValid(company_id);
		if (!c) return false;
		if (company_id == 0 && _settings_client.network.goal == CITYBUILDER) return false;
		c->locked = !c->locked;
		int msg_id = MSG_MOD_LOCK;
		if (!c->locked) msg_id++;

		//417  //Moderator [{str}] has locked company: {str} (#{int})
		//418  //Moderator [{str}] has unlocked company: {str} (#{int})
		CV_BroadcastMessage(msg_id, "ssi", from_irc ? _irc_name.c_str() : ci->client_name, c->name, company_id);
		if(from_irc) CV_ClientMessage(msg_id, from_id, "ssi", _irc_name.c_str(), c->name, company_id);

		char company_name[NETWORK_COMPANY_NAME_LENGTH] = "bugus";
		SetDParam(0, company_id);
		GetString(company_name, STR_COMPANY_NAME, lastof(company_name));

		DB_LogMod(c->locked ? "LCK" : "LCKU", NULL, from_irc ? from_id : ci->player_id, from_irc ? _irc_name.c_str() : ci->client_name, company_name, company_id);
		return false;
	}
	CV_ClientMessage(MSG_LOCK_USE, from_id); //Usage: !lockp <company-id>
	return false;
}

DEF_CHAT_CMD(chatadmin_unpause)
{
	CV_UnpauseGame();
	return false;
}

DEF_CHAT_CMD(chatadmin_irc)
{
	// Syntax : irc <start/stop>
	// Must have 1 argument
	if (argc >= 2) {
		if (strncmp(argv[1], "start", 5) == 0) {
			CV_ClientMessage("irc ok", from_id);
			_settings_client.network.irc = true;
			bot.startrequest = true;
			return false;
		}
		else if (strncmp(argv[1], "stop", 4) == 0) {
			_settings_client.network.irc = false;
			bot.stoprequest = true;
			CV_ClientMessage("irc ko", from_id);
			return false;
		}
		else if (strcmp(argv[1], "status") == 0) {
			CV_ClientMessage(bot.GetStatusMessage().c_str(), from_id);
			return false;
		}
		else if (strcmp(argv[1], "restart") == 0) {
			// restart is nice when changing bot name, or irc server
			// irc stop will loose contact with bot from irc
			bot.restartrequest = true;
			return false;
		}
		if (argc >= 3) {
			if (strcmp(argv[1], "server") == 0) {
				strecpy(_settings_client.network.irc_server, argv[2], lastof(_settings_client.network.irc_server));
				bot.restartrequest = true;
			}
		}
	}
	CV_ClientMessage("usage: irc <start|stop|status|restart>", from_id);
	return false;
}

DEF_CHAT_CMD(chatadmin_ircthread)
{
	// ircth <start|stop|status>
	if (argc == 2) {
		if (strcmp(argv[1], "start") == 0) {
			if (_irc_thread == NULL && !bot.mustrun) {
				CV_StartIrcThread();
				CV_ClientMessage("thread started", from_id);
			}
			else {
				CV_ClientMessage("thread running", from_id);
			}
		}
		else if (strcmp(argv[1], "stop") == 0) {
			if ((_irc_thread != NULL) && (bot.mustrun)){
				CV_ClientMessage("waiting for thread to to stop", from_id);
				CV_StopIrcThread();
				// Should wait for thread end with join....
			}
			else {
				CV_ClientMessage("thread not running", from_id);
			}
		}
		return false;
	}
	CV_ClientMessage("ircth <start|stop>", from_id);
	return false;
}

DEF_CHAT_CMD(chatadmin_move)
{
	// Syntax :
	// move <#client> <#company> : move the client to the company
	// move <#company> : move the requester to the company (admin or mod)
	// Need 2 or 3 arg count
	if (argc == 2 || argc == 3) {
		// Cant move itself if from irc
		if (argc == 2 && from_irc){
			CV_ClientMessage(MSG_MOVE_INV, from_id);
			return false;
		}

		// Get company id according arg count
		CompanyID company_id = (CompanyID)strtol(argv[(argc == 2) ? 1 : 2], NULL, 10);
		if(company_id != COMPANY_SPECTATOR) company_id--;

		// Check if company_id is a valid (existing) company unless company_id is spectator
		if(!Company::IsValidID(company_id) && company_id != COMPANY_SPECTATOR){
			CV_ClientMessage(MSG_COMPANY_INV, from_id);
			return false;
		}

		// In citybuilder mode, its bad to move to company 0
		if (_settings_client.network.goal == CITYBUILDER && company_id == COMPANY_FIRST){
			CV_ClientMessage(MSG_MOVE_DENIED, from_id);
			return false;
		}

		NetworkClientInfo *ciToMove;
		ClientID client_id = INVALID_CLIENT_ID;
		if (argc == 2) {
			ciToMove = ci;
		}
		else if (argc == 3) {
			// Get client_id from command
			client_id = (ClientID)strtol(argv[1], NULL, 10);
			ciToMove = NetworkClientInfo::GetByClientID(client_id);
			// Check if Client is invalid
			if (client_id < CLIENT_ID_FIRST || ciToMove == NULL){
				CV_ClientMessage(MSG_CLIENT_INV, from_id);
				return false;
			}
		}
		// Do the Move
		NetworkServerDoMove(ciToMove->client_id, company_id);
		CV_ClientMessage(MSG_MOVE_OK, from_id, "si", ciToMove->client_name, company_id == COMPANY_SPECTATOR ? company_id : (company_id + 1));
	}
	else CV_ClientMessage(MSG_MOVE_HELP, from_id);
	return false;
}

DEF_CHAT_CMD(chat_acceptmoney)
{
	if(ci == NULL) return false;
	Company *c = Company::GetIfValid(ci->client_playas);
	if(c == NULL) return false;
	c->accept_money = !c->accept_money;
	CV_ClientMessage(MSG_ACCEPT_MONEY, from_id);
	return false;
}

DEF_CHAT_CMD(chatadmin_donate)
{
	// donate <source> <destination> <amount>
	if (argc >= 3) {
		//long int sourceID = strtol(argv[1], NULL, 10);
		int destID = (int)strtol(argv[1], NULL, 10);
		int32 cash = (int32)strtol (argv[2], NULL, 10);

		Company *c = Company::GetIfValid(destID - 1);
		// Dest company is not valid or Dest Company does not accept money
		if (c == NULL || !c->accept_money){
			return false;
		}
		c->exclude_rank = true;

		CV_BroadcastMessage(MSG_BALANCE_CHANGE, "ci", (uint)c->index, cash);

		//bool donations = _settings_game.economy.give_money;
		//IConsoleCmdExec("setting give_money 1"); //donate needs this to be enabled
		CompanyID old = _current_company;
		_current_company = OWNER_DEITY;
		DoCommandP(0, (uint32)cash, c->index | (EXPENSES_OTHER << 8), CMD_CHANGE_BANK_BALANCE);
		_current_company = old;
		//if(donations == false) IConsoleCmdExec("setting give_money 0");	//set this back if original value was 0
		return false;
	}
	CV_ClientMessage(MSG_DONATE_HELP, from_id);
	return false;
}

DEF_CHAT_CMD(chatadmin_times)
{
	char msg[64];
	tm *time ;
	time = localtime(&_start_time);
	tm start = *time;
	time = localtime(&_end_time);
	tm end = *time;
	if (argc >= 5) {
		long int argtime;
		argtime = strtol (argv[1], NULL, 10); //start hour
		start.tm_hour = (int)argtime;

		argtime = strtol (argv[2], NULL, 10); //start minute
		start.tm_min = (int)argtime;

		argtime = strtol (argv[3], NULL, 10); //end hour
		end.tm_hour = (int)argtime;

		argtime = strtol (argv[4], NULL, 10); //end minute
		end.tm_min = (int)argtime;

		_start_time = mktime(&start);
		_end_time = mktime(&end);

		if(argc >= 6){
			argtime = strtol (argv[5], NULL, 10); //day modifier
			_start_time += (86400 * (int)argtime);
		}

		if(_end_time - _start_time > 86400) _end_time -= 86400;
		else if(_end_time < _start_time) _end_time += 86400;
	}
	else if (!toChannel){
		CV_ClientMessage("Usage: !times <start-hour> <start-minute> <end-hour> <end-minute> <*day mod>", from_id);
	}

	seprintf(msg, lastof(msg), "START %02i:%02i, END %02i:%02i", start.tm_hour, start.tm_min, end.tm_hour, end.tm_min);
	if(toChannel){
		CV_SendIRC(msg, CLIENT_ID_SERVER, true, true, true);
	}
	else {
		CV_ClientMessage(msg, from_id);
	}
	return false;
}

DEF_CHAT_CMD(chatadmin_setrestart)
{
	char msg[128];
	if (argc == 2) {
		RestartTypes type = (RestartTypes)strtol(argv[1], NULL, 10);

		bool ok = true;
		switch(type) {
			case NOTHING: seprintf(msg, lastof(msg), "restart: no"); break; //0
			case RESTART: seprintf(msg, lastof(msg), "restart: RESTART"); break; //1
			case QUIT:    seprintf(msg, lastof(msg), "restart: QUIT"); break; //2
			case PAUSE:   seprintf(msg, lastof(msg), "restart: PAUSE"); break; //3
			case LOAD:    seprintf(msg, lastof(msg), "restart: LOAD"); break; //4
			default:      seprintf(msg, lastof(msg), "restart: out of range"); ok = false; break;
		}
		if(ok) _restart = type;
	}
	else{
		seprintf(msg, lastof(msg), "Usage: 1=restart, 2=quit, 3=pause, 4=load, 0=nothing. Active: %i", (int)_restart);
	}
	if(toChannel) CV_SendIRC(msg, CLIENT_ID_SERVER, true, true, true);
	else CV_ClientMessage(msg, from_id);
	return false;
}

DEF_CHAT_CMD(chat_allprofit)
{
	Company *c = Company::GetIfValid(ci->client_playas);
	if(c != NULL) CV_AllWithIncome(c);
	return false;
}

DEF_CHAT_CMD(chat_allcargo)
{
	Company *c = Company::GetIfValid(ci->client_playas);
	if(c != NULL) CV_AllCargo(c);
	return false;
}

DEF_CHAT_CMD(chat_allincome)
{
	Company *c = Company::GetIfValid(ci->client_playas);
	if(c != NULL) CV_AllIncome(c);
	return false;
}

DEF_CHAT_CMD(chat_goalcommand)
{
	char msg[64];
	const char * space = " ";
	strecpy(msg, argv[0], lastof(msg));

	int comp = -1;
	if (ci != NULL) {
		comp = ci->client_playas;
	}

	if(argc == 2){ //!cargo x OR !cargo name
		comp  = (int)strtol(argv[1], NULL, 10) - 1;
		if(comp == -1){
			strecat(msg, space, lastof(msg));
			strecat(msg, argv[1], lastof(msg));
			comp = ci->client_playas;
		}
	}
	else if(argc == 3){ //!cargo name x
		comp  = (int)strtol(argv[2], NULL, 10) - 1;
		strecat(msg, space, lastof(msg));
		strecat(msg, argv[1], lastof(msg));
	}

	//DEBUG(console, 0, "checking %s %i", msg, comp);
	CV_Goal goal = CV_IsGoalCommand(msg, from_id, comp);
	if (goal.goal_type == 0) return false; //direct cargo message
	if (goal.goal_type != -1) { //goal message
		CV_SendScore(DESTTYPE_CLIENT, from_id, goal.goal_type, goal.sub_goal);
		if(HasBit(_settings_client.network.allow_save_replay, LSRCHATCMD) && !from_irc){
			DB_Log(DBLCOMM, ci, 0, 0, 0, 0, msg); //DB log command
		}
		return false;
	}
	//DEBUG(console, 0, "%s command not found in goal command", argv[0]);
	// Nothing has been found
	return true;
}

DEF_CHAT_CMD(chatadmin_loadmessage)
{
	DB_LoadAllMessage();
	const char * msg = "Message table reloading";
	if(toChannel) CV_SendIRC(msg, CLIENT_ID_SERVER, true, true, true);
	else CV_ClientMessage(msg, from_id);
	return false;
}

DEF_CHAT_CMD(chatadmin_message)
{
	if (argc == 3)
	{
		std::string message = DB_FindMessage((int)strtol(argv[1], NULL, 10));
		CV_ClientMessage(message.c_str(), from_id);
		return false;
	}
	CV_ClientMessage("message <id>", from_id);
	return false;
}

//show various variables, which are not accessible normally
DEF_CHAT_CMD(chatadmin_xdebug)
{
	char msg[256];

	YearMonthDay ymd;
	ConvertDateToYMD(_date, &ymd);

	char realtime[32], starttime[32], endtime[32];
	time_t now = time(0);
	strftime(realtime, sizeof(realtime), "%F, %T", localtime(&now));
	strftime(starttime, sizeof(starttime), "%F, %T", localtime(&_start_time));
	strftime(endtime, sizeof(endtime), "%F, %T", localtime(&_end_time));

	seprintf(msg, lastof(msg), "gtime<%i.%i.%i>,  now<%s>, start<%s>, end<%s>, REV %s, %s, %u",
		ymd.day, (ymd.month + 1), ymd.year, realtime, starttime, endtime,
		_openttd_revision, _openttd_build_date, (_openttd_newgrf_version & ((1 << 19) - 1))
	);

	if(toChannel) CV_SendIRC(msg, CLIENT_ID_SERVER, true, true, true);
	else{
		CV_ClientMessage(msg, from_id);
	}

	if(argc > 1){
		seprintf(msg, lastof(msg), "IP %s %s", argv[1], CV_IsValidIP(argv[1]) ? "OK" : "KO");
		CV_ClientMessage(msg, from_id);
	}

	return false;
}

DEF_CHAT_CMD(chatadmin_xadmin)
{
	if (argc >= 2) {
		char msg[32];
		//suppress moderator rights
		if(!strncmp(argv[1], "modsup", 6)){
			if(argc == 3){
				int value = (int)strtol(argv[2], NULL, 10);
				_adminonly = (value == 1 ? true : false);
			}
			seprintf(msg, lastof(msg), "mod suppress = %s", _adminonly ? "true" : "false");
		}
		/* cancel game end, currently will preserve scores from previous gameend
		   and if goal/times not changed befere, will end again immidiately
		*/
		else if(!strncmp(argv[1], "gameend", 7)){
			if(argc == 3){
				bool setend = _game_end == -1;
				_game_end = (int)strtol(argv[2], NULL, 10);
				if(setend) CV_SetEnd();
				else _restart_time = time(0) + _game_end;
			}
			seprintf(msg, lastof(msg), "game end = %i", _game_end);
		}
		else if(!strncmp(argv[1], "gamerun", 7)){
			if(argc == 3){
				_game_runs = (int)_settings_client.network.game_runs;
			}
			seprintf(msg, lastof(msg), "game runs = %i/%i", _game_runs, _settings_client.network.game_runs);
		}
		else if(!strncmp(argv[1], "cbreload", 8)){
			DB_LoadCBreq();
			strecpy(msg, "CB requirements reloading", lastof(msg));
		}
		else if(!strncmp(argv[1], "target", 6)){
			if(argc == 3){
				int value = (int)strtol(argv[2], NULL, 10);
				if(value > 0) _target_goal = value;
			}
			seprintf(msg, lastof(msg), "Target = %i", (int)_target_goal);
		}
		else if(!strncmp(argv[1], "gs", 2)){
			GameInstance *game = Game::GetInstance();
			if(game == NULL || game->IsDead()){
				if(argc == 3){
					seprintf(msg, lastof(msg), "script is restarting");
					if (_settings_newgame.game_config != NULL) {
						//_settings_game.game_config = new GameConfig(&_settings_newgame.game_config);
					}
				}
				else
				seprintf(msg, lastof(msg), "script is dead");
			}
			else seprintf(msg, lastof(msg), "script is OK");
		}
		else if(!strncmp(argv[1], "db", 2)){
			if(DB_Connected()) seprintf(msg, lastof(msg), "DB connected");
			else seprintf(msg, lastof(msg), "DB is NOT connected");
		}
		CV_ClientMessage(msg, from_id);
	}
	return false;
}

DEF_CHAT_CMD(chat_topic)
{
	if (argc == 1) {
		int msg_id = 1000;
		std::string topiclist = DB_LoadMessage(msg_id);
		while(topiclist != "not found"){
			CV_ClientMessage(topiclist.c_str(), from_id);
			msg_id++;
			topiclist = DB_LoadMessage(msg_id);
		}
	}
	else if (argc >= 2) {
		int msg_id = 1100 + (int)strtol(argv[1], NULL, 10);
		std::string topic = DB_LoadMessage(msg_id);
		if(msg_id > 1100 && topic != "not found"){
			if(argc == 3) CV_BroadcastMessage(topic.c_str());
			else CV_ClientMessage(topic.c_str(), from_id);
		}
		else CV_ClientMessage("Invalid topic number", from_id);
	}
	return false;
}

DEF_CHAT_CMD(chatmod_sync)
{
	char data[384] = "syncclient";
	uint pos = 10;
	data[pos++] = _settings_client.network.cb_distance_check;
	Company *c = Company::GetIfValid(ci->client_playas);
	if(c != NULL){
		uint8 income2 = 0;
		uint8 units2 = 0;
		for(CargoID i = 0; i < NUM_CARGO; i++){
			uint income = (uint)c->cargo_income[i];
			uint units = (uint)c->cargo_units[i];

			data[pos] = (byte)1;
			data[pos+5] = (byte)1;

			for(uint8 j = 0; j < 4; j++){
				income2 = GB(income, j*8, 8);
				if(income2 == 0){ SetBit(data[pos], j+1); data[pos+j+1] = 0xFF; }
				else data[pos+j+1] = income2;
				units2 = GB(units, j*8, 8);
				if(units2 == 0){ SetBit(data[pos+5], j+1); data[pos+j+6] = 0xFF; }
				else data[pos+j+6] = units2;
			}
			//DEBUG(console, 1, "id %i typ: %i/%i  i %i    u %i", i, (uint8)data[pos], (uint8)data[pos+5], income, units);
			pos += 10;
		}
	}
	DEBUG(console, 1, "sync pos %i size %i", pos, (int)strlen(data));
	CV_ClientMessage(data, from_id);

	return false;
}
//log that admin client joined and check updates
DEF_CHAT_CMD(chat_check)
{
	if (argc == 2) {
		int rev = (int)strtol(argv[1], NULL, 10);
		int last = 0;
		if(rev > 1300 && rev < 1700){ //client DB_RevCheck(RID_CLIENT)
			//New version of Novapolis client is available at http://novapolis.net/downloads
			last = atoi(DB_FindMessage(MSG_CLIENT_REV).c_str());
			if(rev < last) CV_ClientMessage(MSG_NEW_CLIENT, from_id);
			CV_SyncCB(from_id);
		}
		if(rev != 0) DB_Log(DBLCHECK, ci, rev);
	}
	return false;
}
//show vehicle and other limits
DEF_CHAT_CMD(chat_limits){
	//Game limits
	CV_ClientMessage(MSG_LIMITS, from_id);
	if(_citybuilder){
		CV_ClientMessage(MSG_LIM_TOWN_RANGE, from_id, "i", _settings_client.network.cb_distance_check);
	}
	CV_ClientMessage(MSG_LIM_SPREAD, from_id, "iii", _settings_game.station.station_spread, _settings_game.vehicle.max_train_length, _settings_game.vehicle.plane_speed);
	CV_ClientMessage(MSG_LIM_VEHICLES, from_id, "iiii", _settings_game.vehicle.max_trains, _settings_game.vehicle.max_roadveh, _settings_game.vehicle.max_aircraft, _settings_game.vehicle.max_ships);
	CV_ClientMessage(MSG_LIM_TERRA, from_id, "ii", _settings_newgame.construction.terraform_frame_burst, _settings_newgame.construction.terraform_per_64k_frames / 31);
	return false;
}
bool ChatCommandCheck(const char * message, NetworkClientInfo *ci, bool from_irc, int irc_id, bool direct, bool FromChannel)
{
	// *message : command to check
	// *ci : NetworkClientInfo if chat receive from OpenTTD, NULL otherwise
	// from_irc : command comes from IRC => ci must be NULL
	// irc_id : ADMIN or MOD (OP or VOICE)
	// direct : true when called from irc when admin type a command who needs to be redirected to server console. no prefix leading command

	const char * ptr = message;
	static const int TOKENS = 32; //defines max number of strings divided by space
	char * token[TOKENS];
	const char * command;
	const char * nextspace;
	int nTok = 0;
	ChatElement ChatElt;
	//DEBUG(console, 4, "ChatCommandCheck %s, irc %d, direct %d", message, from_irc, direct);
	// remove leading spaces
	while (ptr != NULL && *ptr != '\0' && isspace(*ptr)){
		++ptr;
	}
	// Check for first char - detect a chat command
	if ( (*ptr == '!') || (*ptr == '@') || (*ptr == '/') || direct) {
		// split the message with space
		//[0] : the command
		//[1..TOKENS] : parameters
		command = direct ? ptr : (ptr + 1);
		nextspace = command;
		while (*nextspace != '\0' && nTok < TOKENS) {
			if (*nextspace == ' ') {
				// Allocate some space for token
				token[nTok] = strndup(command, (nextspace - command));
				nTok++;
				command = nextspace + 1;
			}
			nextspace++;
		}
		if (command != nextspace && nTok < TOKENS) {
			token[nTok] = strndup(command, (nextspace - command));
			nTok++;
		}

		if (nTok > 0) {
			ChatCommandRegister();
			ChatElt = ChatCmdList.begin();
			strtolower(token[0]); //check case insensitively
			while ((ChatElt != ChatCmdList.end()) && (strcmp(ChatElt->first, token[0]) != 0)) {
				//DEBUG(console, 8, "Checking Chat Command %s with %s", ChatElt->first, token[0]);
				++ChatElt;
			}

			// Check if something found from the ChatCommand List
			if (ChatElt != ChatCmdList.end() && !direct) {
				/*
				 * Execute if Command is not for admin
				 * Or Command is for admin and player is admin
				 * Or Command is for Moderator and (player is admin or moderator)
				 * Command is irc and call is from irc and (caller is moderator or admin)
				 * When called from IRC, ci is NULL, dont use it !
				 */
				if(HasBit(_settings_client.network.allow_save_replay, LSRCHATCMD) && !from_irc){
					DB_Log(DBLCOMM, ci, 0, 0, 0, 0, token[0]); //DB log command
				}
				//IRC
				if (from_irc) {
					// ci is NULL here
					if ( (ChatElt->second)->irc
							&& ( (ChatElt->second)->role <= RID_PLAYER
								|| ( (ChatElt->second)->role <= RID_MOD && irc_id <= CLIENT_ID_IRC_MOD )
								|| ( (ChatElt->second)->role <= RID_ADMIN && irc_id == CLIENT_ID_IRC_ADMIN )
							)
						)
					{
						//DEBUG(ircbot, 4, "IRC command %s by %s, IdIrc : %d, nTok %d", message, _irc_name.c_str(), irc_id, nTok);
						//when called from channel, but command does not allow it, retreat
						if(FromChannel && (ChatElt->second)->calledFrom != IRCCHANN) return false;

						(ChatElt->second)->ChatCommand(NULL, true, irc_id, nTok, token, FromChannel);
						return false;
					}
				}
				//INGAME
				else {
					// ci is ok here, can be used in test, privilegies check
					if ((ChatElt->second)->role <= ci->player_role) {
						//DEBUG(console, 8, "chat command %s by %s, Admin : %d Mod : %d", message, ci->client_name, DB_IsAdmin(ci->client_id), DB_IsModerator(ci->client_id));
						(ChatElt->second)->ChatCommand(ci, false, ci->client_id, nTok, token, false);
						return false;
					}
				}
			}
			//NOT IN CHATCMDLIST
			else {
				// No Chat Command Found from ChatCommand.
				// it can be something else like goal command (direct=false)
				// Or some command for console(RCON) direct && from_irc
				if (!direct && !from_irc) {
					// This is a !chat command not found in our catalog
					// Check for Goal Command, always not IRC, so ci is ok
					//DEBUG(console, 0, "checking for goal command %s", token[0]);
					if (!chat_goalcommand(ci, from_irc, ci->client_id, nTok, token)){
						return false;
					}
					//DEBUG(console, 0, "goal command not found");
					// If no Goal command found, send it to the console
					// Only for admin
					if (DB_IsAdmin(ci->client_id)) {
						_redirect_console_to_client = (ClientID)ci->client_id;
						IConsoleCmdExec(direct ? message : message + 1);
						_redirect_console_to_client = INVALID_CLIENT_ID;
						return false;
					}
				}
				else {
					// This is a direct command from irc
					// Send to the console
					if (irc_id == CLIENT_ID_IRC_ADMIN) {
						if(FromChannel){
							//allow only setting and saveconfig
							if(    strncmp(message, "setting", 7) != 0
								&& strncmp(message + 1, "setting", 7) != 0
								&& strncmp(message + 1, "saveconfig", 10) != 0)
							{
								return false;
							}
							_redirect_console_to_irc_client = IRC_SERVER;
						}
						else _redirect_console_to_irc_client = IRC_ADMIN;
						_redirect_console_to_client = CLIENT_ID_SERVER;
						strecpy(_redirect_console_to_irc_client_name, _irc_name.c_str(), lastof(_redirect_console_to_irc_client_name));
						//DEBUG(console, 4, "REDIRECT ID %i NAME %s TEXT %s", _redirect_console_to_client, _irc_name.c_str(), _redirect_console_to_irc_client);
						IConsoleCmdExec(direct ? message : message + 1);
						_redirect_console_to_client = INVALID_CLIENT_ID;
						_redirect_console_to_irc_client = IRC_NONE;
						_redirect_console_to_irc_client_name[0] = '\0';
						return false;
					}
				}
			}
			//when not found and not channel command, inform client
			if(!FromChannel){
				if(from_irc) CV_ClientMessage("Command Not Found or Not Available from IRC", irc_id);
				else CV_ClientMessage("Command Not Found", ci->client_id);
			}
			return false;
		}
		// return false : do not send chat to other clients
		return false;
	}
	// Check for stupid user who forget the prefix
	if (strncmp(ptr, "login", 5) == 0 || strncmp(ptr + 1, "login", 5) == 0) {
		CV_ClientMessage(MSG_LOGIN_USE, ci->client_id);
		return false;
	}
	// return true : send chat to other clients
	return true;
	// Remember to free all tokens ??
	/*nTok = 0;
	while(token[nTok] != NULL){
		free(token[nTok]);
	}*/
}

void ChatCommandRegister(void)
{
	if (!ChatCmdList.empty()) return;
	// ChatCmd(ChatCmdProc *pChatCmdProc, bool phidden, UserRoles role, bool irc, ChatCmdIrc calledFrom)

	ChatCmdList[const_cast<char *>("help")]         = new ChatCmd(chat_help,        false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("topic")]        = new ChatCmd(chat_topic,       false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("hint")]         = new ChatCmd(chat_hint,        false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("score")]        = new ChatCmd(chat_score,       false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("rules")]        = new ChatCmd(chat_rules,       false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("login")]        = new ChatCmd(chat_login,       false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("timeleft")]     = new ChatCmd(chat_timeleft,    false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("goal")]         = new ChatCmd(chat_goal,        false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("quest")]        = new ChatCmd(chat_minigoal,    false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("admin")]        = new ChatCmd(chat_admin,       false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("town")]         = new ChatCmd(chat_town,        false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("clients")]      = new ChatCmd(chat_clients,     false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("info")]         = new ChatCmd(chat_info,        false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("resetme")]      = new ChatCmd(chat_resetme,     false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("best")]         = new ChatCmd(chat_best,        false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("me")]           = new ChatCmd(chat_me,          false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("rank")]         = new ChatCmd(chat_rank,        false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("name")]         = new ChatCmd(chat_name,        false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("saveme")]       = new ChatCmd(chat_saveme,      false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("commands")]     = new ChatCmd(chat_commands,    false, RID_PLAYER, true);

	ChatCmdList[const_cast<char *>("maprestart")]   = new ChatCmd(chat_maprestart,  true, RID_ADMIN, false);
	// delete command is reserved for admin - testing ?
	ChatCmdList[const_cast<char *>("delete")]       = new ChatCmd(chatadmin_delete, true, RID_ADMIN, false);

	ChatCmdList[const_cast<char *>("goalhelp")]     = new ChatCmd(chat_goalhelp,    false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("cargohelp")]    = new ChatCmd(chat_cargohelp,   false, RID_PLAYER, false);

	ChatCmdList[const_cast<char *>("avg")]          = new ChatCmd(chat_avg,         true,  RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("target")]       = new ChatCmd(chat_avg,         false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("acceptmoney")]  = new ChatCmd(chat_acceptmoney, true,  RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("register")]     = new ChatCmd(chat_register,    true,  RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("ads") ]         = new ChatCmd(chat_ads,         false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("limits") ]      = new ChatCmd(chat_limits,      false, RID_PLAYER, true);
	ChatCmdList[const_cast<char *>("nbz")]          = new ChatCmd(chatadmin_nbz,    true,  RID_ADMIN, false);

	ChatCmdList[const_cast<char *>("check")]        = new ChatCmd(chat_check,       true,  RID_PLAYER, false);

	//specific quest commands
	ChatCmdList[const_cast<char *>("allprofit")]    = new ChatCmd(chat_allprofit,   false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("allcargo")]     = new ChatCmd(chat_allcargo,    false, RID_PLAYER, false);
	ChatCmdList[const_cast<char *>("allincome")]    = new ChatCmd(chat_allincome,   false, RID_PLAYER, false);

	// Admin or mod commands also avaible from irc
	ChatCmdList[const_cast<char *>("ban")]          = new ChatCmd(chatmod_ban,      false, RID_MOD, true);
	ChatCmdList[const_cast<char *>("kick")]         = new ChatCmd(chatmod_kick,     false, RID_MOD, true);
	ChatCmdList[const_cast<char *>("reset")]        = new ChatCmd(chatmod_reset,    false, RID_MOD, true);
	ChatCmdList[const_cast<char *>("modhelp")]      = new ChatCmd(chatmod_modhelp,  false, RID_MOD, true);
	ChatCmdList[const_cast<char *>("lockp")]        = new ChatCmd(chatmod_lockp,    false, RID_MOD, true);
	ChatCmdList[const_cast<char *>("banip")]        = new ChatCmd(chatmod_banip,    false, RID_ADMIN, true);

	ChatCmdList[const_cast<char *>("sync")]         = new ChatCmd(chatmod_sync,     true,  RID_MOD, false);

	// Admin only commands also avaible from irc
	ChatCmdList[const_cast<char *>("unpause")]      = new ChatCmd(chatadmin_unpause, false, RID_ADMIN, true);
	ChatCmdList[const_cast<char *>("setrestart")]   = new ChatCmd(chatadmin_setrestart, false, RID_ADMIN, true, IRCCHANN);
	ChatCmdList[const_cast<char *>("irc")]          = new ChatCmd(chatadmin_irc,     false, RID_ADMIN, true);
	ChatCmdList[const_cast<char *>("ircth")]        = new ChatCmd(chatadmin_ircthread, false, RID_ADMIN, true);
	ChatCmdList[const_cast<char *>("move")]         = new ChatCmd(chatadmin_move,    false, RID_MOD, true);
	ChatCmdList[const_cast<char *>("donate")]       = new ChatCmd(chatadmin_donate,  false, RID_ADMIN, true);
	ChatCmdList[const_cast<char *>("times")]        = new ChatCmd(chatadmin_times,   false, RID_ADMIN, true, IRCCHANN);

	ChatCmdList[const_cast<char *>("loadmessage")]  = new ChatCmd(chatadmin_loadmessage, false, RID_ADMIN, true, IRCCHANN);
	ChatCmdList[const_cast<char *>("message")]      = new ChatCmd(chatadmin_message, false, RID_ADMIN, true);
	ChatCmdList[const_cast<char *>("xdebug")]       = new ChatCmd(chatadmin_xdebug,  false, RID_ADMIN, true, IRCCHANN);
	ChatCmdList[const_cast<char *>("xadmin")]       = new ChatCmd(chatadmin_xadmin,  false, RID_ADMIN, true);

	//ChatCmdList[const_cast<char *>("")]           = new ChatCmd(chat_,             false, RID_PLAYER, false);
}


