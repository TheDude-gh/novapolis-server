#include "luuk_db.h"
#include "luuk.h"
#include "luuk_goal.h"
#include "luuk_cb.h"
#include "luuk_msg.h"

#include <stdarg.h>	//... va_arg
#include <mysql++.h>	//mysql
#include "network_server.h"	//FOR_ALL_CLIENT_SOCKETS
#include "../3rdparty/md5/md5.h" //openttd md5
#include "../cargotype.h"	//CargoSpec
#include "../object_type.h"	//HQ
#include "../console_func.h"	//IConsolePrintF
#include "../date_func.h"	//_date
#include "../core/random_func.hpp"	//InteractiveRandom
#include "../strings_func.h"	//SetDParam
#include "../command_func.h"	//NetworkSendCommand
#include "../company_func.h" //_current_company
//#include "../game/game.hpp" //Game::GetInstance()
#include "../game/game_config.hpp"
//#include "../game/game_info.hpp"
//#include "../game/game_instance.hpp" //Game::isDead()
#include "../debug.h" //debug
#include <sstream> //mysql query
#include <string>

using namespace mysqlpp;
using namespace std;

Connection conn(false);

uint16 _db_id_random = 0; //id_random db value, picks id_goal_random
uint16 _db_id_timetable = 0; //id_timetable db value, to save id_goal_random in timetable
uint16 _id_goal_random = 0; //id_goal_random db_value, to save into ottd_game
uint8 _mode_industry = 0; //active industry set, Original=0, ECS=1, FIRS=2, YETI=3

uint8 _cv_game_mode = 0;
uint _id_newgrf_set = 0;
uint8 _id_gamescript = 0;

//from luuk_db.h
int DB_GetClientPoints(uint16 player_id);
int DB_GetClientLvl(uint16 player_id);
int DB_GetClientMinigoalMinLvl(uint16 player_id);
std::string DB_GetClientCountryCode(const char * ip);
int DB_InsertClient(int from_id, int id_web_user, const char * name);
int DB_GetClientID(char * name);
int DB_GetClientIDfromWeb(char * name);
int DB_CompClientPassFromWeb(char * name, char * pass);
uint16 DB_GetWebID(uint16 player_id);
uint8 DB_GetWebRid(uint16 uid);
int DB_InsertIP(const char * ip);
void DB_UpdateUseClientIp(uint id_ip, int client_id);

//points
void DB_UpdateGameCompanyClientAddPoints(uint id_company_game, uint player_id, int points, int rpoints);
void DB_UpdateClientCredits(uint id_company_game, uint player_id, int credits);
void DB_saveRank(uint16 player_id, int points, int rpoints, int credits, uint id_cg);
/*  Find messages from tables */
template <class T>T DB_FindMiniGoal(int id_minigoal, OttdMinigoalMessage type);
std::string DB_FindMiniGoal(int id_minigoal, OttdMinigoalMessage type);
std::string DB_FindGoalType(int id_goaltype, OttdGoalMessage type);

void DB_LoadGameSettingServer(Row row); //server only settings
void DB_LoadGameSettingServerTimetable(Row row); //common for server and timetable
void DB_LoadGameSettingServerRandom(Row row); //common for server and goal_random
void DB_LoadGameSettingTimetable(Row row); //timetable only settings
void DB_LoadGameSettingCommon(Row row); //common for server, timetable and goal_random
void DB_LoadGRFs();
void DB_LoadGameScriptSettings();
void DB_LoadTownNames();
void DB_CleanClientGame();
uint16 DB_Pick_next_goal();
string md5_sum(const char * str);

//query functions
uint DB_Insert(const char * ins);
uint DB_Insert(Query *query);
void DB_Update(const char * up);
void DB_Update(Query *query);
void mysqlerror(Query *query);
void mysqldebug(Query *query);
Money DB_GetAvgScore(int id_goal_random);

template <class T>
T DB_Get(const char * q, const char * what);
template <class T>
T DB_Get(Query *query);
template <class T>
T DB_Get(Query *query, const char * what);
string DB_Get(Query *query);
Row DB_GetRow(Query *query);

template <class T>
std::string CV_Input(T input)
{
	std::stringstream outs;
	outs << input;
	std::string s = outs.str();
	return s;
}

cDbMessageMiniGoal::cDbMessageMiniGoal(int p_iMiniGoalId, uint8 p_bGoalType, int p_iSubgoal, const char * p_sName, Money p_mValue, int8 p_iPoint, uint8 p_bLevel, const char * p_sQuest, const char * p_sStory){
	iMiniGoalId = p_iMiniGoalId;
	bGoalType = p_bGoalType;
	iSubgoal = p_iSubgoal;
	sName.assign(p_sName);
	mValue = p_mValue;
	iPoint = p_iPoint;
	bLevel = p_bLevel;
	sQuest.assign(p_sQuest);
	sStory.assign(p_sStory);
}

cDbMessageGoalType::cDbMessageGoalType(int p_iGoalType, const char * p_sName, int p_iValue, const char * p_sLine, const char * p_sUnits, const char * p_sGoal, const char * p_sCommand, const char * p_sGoal2){
	iGoalType = p_iGoalType;
	sName.assign(p_sName);
	iValue = p_iValue;
	sLine.assign(p_sLine);
	sUnits.assign(p_sUnits);
	sGoal.assign(p_sGoal);
	sCommand.assign(p_sCommand);
	sGoal2.assign(p_sGoal2);
}

template <class T>
T cDbMessageMiniGoal::FindMiniGoal(OttdMinigoalMessage type){
	switch(type){
		case MG_GOAL_TYPE: return (T)bGoalType;
		case MG_SUBGOAL: return (T)iSubgoal;
		case MG_VALUE: return (T)mValue;
		case MG_POINT: return (T)iPoint;
		case MG_LEVEL: return (T)bLevel;
		default: return (T)0;
	}
}
std::string cDbMessageMiniGoal::FindMiniGoalMessage(OttdMinigoalMessage type){
	switch(type){
		case MG_NAME: return sName;
		case MG_QUEST: return sQuest;
		case MG_STORY: return sStory;
		default: return "";
	}
}

int cDbMessageGoalType::FindGoalType(OttdGoalMessage type){
	switch(type){
		case GM_GOAL_TYPE: return iGoalType;
		case GM_DEF: return iValue;
		default: return 0;
	}
}

std::string cDbMessageGoalType::FindGoalTypeMessage(OttdGoalMessage type){
	switch(type){
		case GM_LINE: return sLine;
		case GM_UNITS: return sUnits;
		case GM_NAME: return sName;
		case GM_GOAL: return sGoal;
		case GM_COMMAND: return sCommand;
		case GM_GOAL2: return sGoal2;
		default: return "";
	}
}

cDbMessage::cDbMessage(int p_iMesgId, const char * p_sEn)
{
	this->iMesgId = p_iMesgId;
	this->sEn.assign(p_sEn);
}

std::string cDbMessage::DbGetMessage()
{
	return this->sEn;
}

cMessageList::cMessageList(int idmessage, int idserver,  int order = 0, int month = 0)
{
	iMessageId = idmessage;
	iServerId = idserver;
	iOrder = order;
	iMonth = month;
}

int cMessageList::MessageId(int id_server = 99, bool from_client = false)
{
	if ((iServerId == 99 || iServerId == id_server) && (iMonth == 0 || iMonth == _cur_month + 1 || from_client)){
		return iMessageId;
	}
	return 0;
}

DbMessage _dbmessage;
DbMessageMiniGoal _dbmessageminigoal;
DbMessageGoalType _dbmessagegoaltype;
MessageList _messagehelp;
MessageList _messagehelpmod;
MessageList _messagecbhint;
MessageList _messagerules;
MessageList _messageads;

void DB_LoadMessageAlt(MessageList *message_list, const char * table_name)
{
	if (DB_Connected()) {
		message_list->clear();
		Query query = conn.query("SELECT `id_msg`, `id_server` FROM `");
		query << table_name << "` ORDER BY `id_msg`";
		if (UseQueryResult res = query.use()){
			while (Row row = res.fetch_row()){
				int id_message = (int)row["id_msg"];
				int id_server  = (int)row["id_server"];
				message_list->push_back( new cMessageList(id_message, id_server) );
			}
		}
	}
}

void DB_LoadMessageAltAd(MessageList *message_list)
{
	if (DB_Connected()) {
		message_list->clear();
		Query query = conn.query("SELECT * FROM `ottd_ad` WHERE `id_server` = '99' OR `id_server` = '");
		query << _settings_client.network.server_id << "' ORDER BY `id_server`, `id_msg`, `month`, `order`";
		if (UseQueryResult res = query.use()){
			while (Row row = res.fetch_row()){
				int id_message = (int)row["id_msg"];
				int id_server  = (int)row["id_server"];
				int order  = (int)row["order"];
				int month  = (int)row["month"];
				message_list->push_back( new cMessageList(id_message, id_server, order, month) );
			}
		}
	}
}

void DB_LoadMessageMiniGoal()
{
	if (DB_Connected()) {
		// Start with an empty storage
		_dbmessageminigoal.clear();
		Query query = conn.query("SELECT * FROM `ottd_mini_goal` WHERE `id_mini_goal` IN (SELECT `id_mini_goal` FROM `ottd_mini_goal_server` WHERE `id_server` = '");
		query << _settings_client.network.server_id << "') ORDER BY `id_mini_goal`";
		if (UseQueryResult res = query.use()){
			while (Row row = res.fetch_row()){
				int id_minigoal = (int)row["id_mini_goal"];
				_dbmessageminigoal[id_minigoal] = new cDbMessageMiniGoal(
					id_minigoal,
					row["id_goal_type"] == mysqlpp::null ? 0 : (uint8)row["id_goal_type"],
					row["sub_goal"] == mysqlpp::null ? 0 : (int)row["sub_goal"],
					row["name"] == mysqlpp::null ? "" : row["name"],
					row["value"] == mysqlpp::null ? (Money)0 : (Money)row["value"],
					row["point"] == mysqlpp::null ? 0 : (int8)row["point"],
					row["level"] == mysqlpp::null ? 0 : (uint8)row["level"],
					row["quest"] == mysqlpp::null ? "" : row["quest"],
					row["story"] == mysqlpp::null ? "" : row["story"]);
			}
		}
		DEBUG(database, 1, "minigoal size %d", (int)_dbmessageminigoal.size());
	}
}

void DB_LoadMessageGoalType()
{
	if (DB_Connected()) {
		// Start with an empty storage
		_dbmessagegoaltype.clear();
		Query query = conn.query("SELECT * FROM `ottd_goal_type` WHERE `name` != '###' ORDER BY `id_goal_type`");
		if (UseQueryResult res = query.use()){
			while (Row row = res.fetch_row()){
				int id_goaltype = (int)row["id_goal_type"];
				_dbmessagegoaltype[id_goaltype] = new cDbMessageGoalType(
					id_goaltype,
					row["name"] == mysqlpp::null ? "" : row["name"],
					row["def_value"] == mysqlpp::null ? 0 : (int)row["def_value"],
					row["text_1line"] == mysqlpp::null ? "" : row["text_1line"],
					row["text_units"] == mysqlpp::null ? "" : row["text_units"],
					row["text_goal"] == mysqlpp::null ? "" : row["text_goal"],
					row["text_command"] == mysqlpp::null ? "" : row["text_command"],
					row["text_goal2"] == mysqlpp::null ? "" : row["text_goal2"]);
			}
		}
		DEBUG(database, 1, "goaltype size %d", (int)_dbmessagegoaltype.size());
	}
}

void DB_LoadAllMessage()
{
	if (DB_Connected()) {
		// Start with an empty storage
		DEBUG(database, 1, "Loading message table");
		_dbmessage.clear();
		Query query = conn.query("SELECT `id_message`, `en` FROM `ottd_message`");
		if (StoreQueryResult res = query.store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				Row row = *it;
				int id_message = ((int)row["id_message"]);
				_dbmessage[id_message] = new cDbMessage( id_message,
					row["en"] == mysqlpp::null ? "" : row["en"]);
			}
		}
		DEBUG(database, 1, "message size %d", (int)_dbmessage.size());

		DB_LoadMessageAlt(&_messagehelp, "ottd_help");
		DB_LoadMessageAlt(&_messagehelpmod, "ottd_help_mod");
		DB_LoadMessageAlt(&_messagerules, "ottd_rules");
		DB_LoadMessageAltAd(&_messageads);
		if (_citybuilder) {
			DB_LoadMessageAlt(&_messagecbhint, "ottd_msg_cb_hint");
		}
		DB_LoadMessageGoalType();
		if(_settings_client.network.cv_minigoals){
			DB_LoadMessageMiniGoal();
		}
	}
}

void DB_LoadMsgs(int from_id, OttdAltMessage table)
{
	MessageList *message_list;

	switch (table) {
		case OTTD_HELP:
			message_list = &_messagehelp;
			break;
		case OTTD_MOD_HELP:
			message_list = &_messagehelpmod;
			break;
		case OTTD_CB_HINT:
			message_list = &_messagecbhint;
			break;
		case OTTD_RULES:
			message_list = &_messagerules;
			break;
		case OTTD_AD:
			message_list = &_messageads;
			break;
		default:
			return;
	}
	MessageListIterator message = message_list->begin();
	while (message != message_list->end()) {
		int idmessage = (*message)->MessageId(_settings_client.network.server_id, from_id != 0);
		if (from_id == 0 && idmessage > 0) CV_BroadcastMessage(idmessage); //adverts - broadcast
		else if (idmessage > 0) CV_ClientMessage(idmessage, from_id); //other stuff
		message++;
	}
}

CV_Goal DB_IsSubGoalCommand(char * msg)
{
	CV_Goal goal;
	goal.goal_type = -1;
	goal.sub_goal = -1;

	DbMsgGTiter DbGMelement;
	for (DbGMelement = _dbmessagegoaltype.begin(); DbGMelement != _dbmessagegoaltype.end(); ++DbGMelement) {
		std::string command = (DbGMelement->second)->FindGoalTypeMessage(GM_COMMAND);
		size_t pos;
		pos = command.find("{int}");
		if ((pos != string::npos) && !command.empty()){
			DEBUG(console, 1, "check for gt  %s to %s", command.c_str(), msg);
			if (command.compare(0, command.length() - 5, msg, command.length() - 5) == 0) {
				goal.goal_type = (DbGMelement->second)->FindGoalType(GM_GOAL_TYPE);
				goal.sub_goal = strtol (msg + pos, NULL, 10);
				return goal;
			}
		}
	}
	return goal;
}

CV_Goal DB_IsGoalCommand(char * msg) //is command goal command?(db ottd_goal_type)
{
	CV_Goal goal;
	goal.goal_type = -1;
	goal.sub_goal = -1;

	DbMsgGTiter DbGMelement;
	for (DbGMelement = _dbmessagegoaltype.begin(); DbGMelement != _dbmessagegoaltype.end(); ++DbGMelement) {
		std::string command = (DbGMelement->second)->FindGoalTypeMessage(GM_COMMAND);
		size_t bracket;
		bracket = command.find("{");
		if ( (bracket == string::npos) && !command.empty() && (command.compare(0, command.length(), msg, command.length()) == 0) ) {
			goal.goal_type = (DbGMelement->second)->FindGoalType(GM_GOAL_TYPE);
			DEBUG(console, 1, "check for gt  %s to %s %i", command.c_str(), msg, goal.goal_type);
			return goal;
		}
	}
	return goal;
}

void DB_PrintGoalCommands(int from_id)
{
	std::string commands = "!";
	bool first = true;
	DbMsgGTiter DbGMelement;
	for (DbGMelement = _dbmessagegoaltype.begin(); DbGMelement != _dbmessagegoaltype.end(); ++DbGMelement) {

		std::string comm = (DbGMelement->second)->FindGoalTypeMessage(GM_COMMAND);
		if (!first && !comm.empty()){
			commands.append(", !");
		}
		commands.append(comm);
		first = false;
	}
	CV_ClientMessage(MSG_HELP4, from_id, "s", commands.c_str());
}

void CV_Me(int from_id)
{
	NetworkClientInfo * ci = NetworkClientInfo::GetByClientID((ClientID)from_id);
	if (ci == NULL) return;
	if (ci->player_id == 0) {
		CV_ClientMessage(MSG_LOGGED_NOT, from_id);
		return;
	}
	if (DB_Connected()) {
		Query query = conn.query("SELECT COUNT(`id_company_game`) FROM `ottd_game_company_client` WHERE `id_client` ='");
		query << ci->player_id << "' AND `point` > '0'";
		int count = DB_Get<int>(&query);

		int point = 0;
		int rpoint = 0;
		Query query2 = conn.query("SELECT `point`, `rpoint` FROM `ottd_client` WHERE `id_client`='");
		query2 << ci->player_id << "' AND `locked` = '0'";
		if (UseQueryResult res = query2.use()){
			while (Row row2 = res.fetch_row()){
				point = (int)row2["point"];
				rpoint = (int)row2["rpoint"];
			}
		}

		Query query3 = conn.query("SELECT COUNT(`id_client`) FROM `ottd_client` WHERE `rpoint`>='");
		query3 << rpoint << "' AND `locked` = '0'";
		int position = DB_Get<int>(&query3);
		CV_ClientMessage(MSG_MYRANK, from_id, "siiii", ci->client_name, position, rpoint, point, count);
		return;
	}
}

void CV_Rank(int from_id, int count, int from_position, bool ordertype)
{
	if (DB_Connected()) {
		std::string orderby = "";
		if(ordertype) orderby = "rpoints";
		else orderby = "points";

		Query query = conn.query("SELECT COUNT(`ottd_game_company_client`.`point`) AS rated, `ottd_game_company_client`.`id_client`, SUM(`ottd_game_company_client`.`point`) AS `points`, (SUM(`ottd_game_company_client`.`rpoint`)+1000) AS `rpoints`, `ottd_client`.`name`");
		query << " FROM `ottd_game_company_client` INNER JOIN `ottd_client` ON `ottd_game_company_client`.`id_client` = `ottd_client`.`id_client` WHERE `ottd_game_company_client`.`point` > 0 AND `locked` != '1' GROUP BY `id_client` HAVING `rpoints`!=0 ORDER BY `";
		query << orderby << "` DESC LIMIT " << from_position << ", " << count << ";";

		if (StoreQueryResult res = query.store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				Row row = *it;
				CV_ClientMessage(MSG_RANK, from_id, "isiii", (from_position + 1), ((std::string)row["name"]).c_str(), (int)row["rpoints"], (int)row["points"], (int)row["rated"]);
				from_position++;
			}
		}
	}
}

//minigoals commands
void DB_MinigoalsList(NetworkClientInfo * ci, int client_to_show)
{
	if (!DB_Connected()) return;

	uint16 player_id = 0;
	Company *c;
	bool owner = false;

	if(client_to_show == INVALID_CLIENT_ID){ //show client who activated command
		c = Company::GetIfValid(ci->client_playas);
		player_id = c != NULL ? c->client_owner : ci->player_id; //display minigoals of company owner or player if spec
	}
	else{ //show client we want to see
		NetworkClientInfo *ci2 = NetworkClientInfo::GetByClientID((ClientID)client_to_show);
		if(ci2 == NULL) return;
		c = Company::GetIfValid(ci2->client_playas);
		player_id = c != NULL ? c->client_owner : ci2->player_id;
	}

	//get min level of available quest
	int lvl_quest = DB_GetClientMinigoalMinLvl(player_id);
	int lvl_player = DB_GetClientLvl(player_id);
	if(lvl_player < lvl_quest){
		CV_ClientMessage(MSG_LEVEL_UP, ci->client_id);
		return;
	}
	int lvl = (int)min(lvl_player, lvl_quest);
	if(client_to_show > 1000) lvl = client_to_show - 1000; //to show quests of different levels (admin only)
	if (lvl == 0) {
		CV_ClientMessage(MSG_QUESTS_ALL, ci->client_id);
		return;
	}

	if(c != NULL){
		if(c->client_owner == INVALID_CLIENT_ID){
			CV_ClientMessage(MSG_NO_OWNER, ci->client_id);
			return;
		}
		else{
			const NetworkClientInfo *ciowner;
			FOR_ALL_CLIENT_INFOS(ciowner) {
				if(ciowner->player_id == c->client_owner){
					CV_ClientMessage(MSG_OWNER, ci->client_id, "s", ciowner->client_name);
					owner = true;
					break;
				}
			}
			if(!owner){
				CV_ClientMessage(MSG_OWNER_BAD, ci->client_id);
				return;
			}
		}
		CV_ClientMessage(MSG_QUEST_REMAIN, ci->client_id, "ui", (_settings_client.network.cv_minigoals - c->minigoal), lvl);
	}
	//query will get only non completed quest enabled on current server for the client and his level
	Query query = conn.query("SELECT `id_mini_goal` FROM `ottd_mini_goal` WHERE `id_mini_goal` NOT IN (SELECT `id_mini_goal` FROM `ottd_client_goal` WHERE `id_client`='");
	query << player_id << "') AND `id_mini_goal` IN (SELECT `id_mini_goal` FROM `ottd_mini_goal_server` WHERE `id_server` = '";
	query << _settings_client.network.server_id << "') AND `level`<='" << lvl << "';";
	if (StoreQueryResult res = query.store()) {
		bool no_minigoals = true;
		StoreQueryResult::const_iterator it;
		for (it = res.begin(); it != res.end(); ++it) {
			Row row = *it;

			if (no_minigoals) {
				no_minigoals = false;
				CV_ClientMessage(MSG_QUESTS_AVAILABLE, ci->client_id);
			}
			int id_mini_goal = (int)row["id_mini_goal"];
			uint percent = 0;

			int id_goal_type = DB_FindMiniGoal<int>(id_mini_goal, MG_GOAL_TYPE);
			if(id_goal_type == 0) continue; //skip invalid

			if (c != NULL) {
				int subgoal = -1;

				subgoal = DB_FindMiniGoal<int>(id_mini_goal, MG_SUBGOAL);
				Money value = DB_FindMiniGoal<Money>(id_mini_goal, MG_VALUE);

				if (CV_CalculateCompanyGoalValue(c, id_goal_type, subgoal, value) < 0) {
					percent = 0;
				}
				else {
					percent = (uint) (CV_CalculateCompanyGoalValue(c, id_goal_type, subgoal, value) * 100 / value);
				}
				if (percent > 100) percent = 100;
			}

			CV_ClientMessage(MSG_QUEST_PROGRESS, ci->client_id, "uissu",
				(uint)id_mini_goal,
				DB_FindMiniGoal<int>(id_mini_goal, MG_POINT),
				DB_FindMiniGoal(id_mini_goal, MG_QUEST).c_str(),
				DB_FindMiniGoal(id_mini_goal, MG_NAME).c_str(),
				percent);
		}
		if (no_minigoals) {
			//No more quests available on this Quest Server! Please play on our another Quest servers!
			CV_ClientMessage(MSG_NO_QUEST_SERVER, ci->client_id);
		}
	}
}

void DB_CheckMinigoals(NetworkClientInfo * ci, Company *c)
{
	if (DB_Connected()) {
		////get min level of available quest
		int lvl_quest = DB_GetClientMinigoalMinLvl(ci->player_id);
		int lvl_player = DB_GetClientLvl(ci->player_id);
		if(lvl_player < lvl_quest) return; //need level up
		int lvl = min(lvl_player, lvl_quest);
		if(lvl == 0){ //all done, disable doing anything this game
			c->minigoal = _settings_client.network.cv_minigoals;
			return;
		}
		//query will get only non completed quest enabled on current server for the client and his level
		Query query = conn.query("SELECT `id_mini_goal` FROM `ottd_mini_goal` WHERE `id_mini_goal` NOT IN (SELECT `id_mini_goal` FROM `ottd_client_goal` WHERE `id_client`='");
		query << ci->player_id << "') AND `id_mini_goal` IN (SELECT `id_mini_goal` FROM `ottd_mini_goal_server` WHERE `id_server` = '";
		query << _settings_client.network.server_id << "') AND `level` <= '" << lvl << "';";
		if (StoreQueryResult res = query.store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				Row row = *it;

				int id_mini_goal = (int)row["id_mini_goal"];
				int subgoal = -1;
				int id_goal_type = DB_FindMiniGoal<int>(id_mini_goal, MG_GOAL_TYPE);
				subgoal = DB_FindMiniGoal<int>(id_mini_goal, MG_SUBGOAL);
				Money value = DB_FindMiniGoal<Money>(id_mini_goal, MG_VALUE);

				if (id_goal_type != 0 && (CV_CalculateCompanyGoalValue(c, id_goal_type, subgoal, value) >= value)){//check goal
					int point = DB_FindMiniGoal<int>(id_mini_goal, MG_POINT);
					CV_ClientMessage(MSG_QUEST_COMPLETED, ci->client_id, "si", DB_FindMiniGoal(id_mini_goal, MG_QUEST).c_str(), point);

					DB_UpdateCompanyGameAddPoints(c->idcompany, point);
					DB_saveRank(ci->player_id, point, 0, 0, c->idcompany);
					DB_UpdateClientCredits(c->idcompany, ci->player_id, (int)(point / 4));

					uint date_create = 0;
					std::string date_create_ingame = "";
					Query query2 = conn.query("SELECT `date_create`, `date_create_ingame` FROM `ottd_company_game` WHERE `id_company_game` = '");
					query2 << c->idcompany << "' LIMIT 1";
					if (StoreQueryResult res2 = query2.store()) {
						StoreQueryResult::const_iterator it2;
						for (it2 = res2.begin(); it2 != res2.end(); ++it2) {
							Row row2 = *it2;
							date_create = (uint)row2["date_create"];
							date_create_ingame = (std::string)row2["date_create_ingame"];
						}
					}

					Query query3 = conn.query("INSERT INTO `ottd_client_goal` (`id_mini_goal`, `id_client`, `id_game`, `date_create`, `date_finished`, `id_company_game`, `date_create_ingame`, `date_finished_ingame`) VALUES ('");
					query3 << (uint)row["id_mini_goal"] << "', '" << ci->player_id << "', '" << _game_id << "', '" << date_create << "', UNIX_TIMESTAMP(), '" << c->idcompany << "', '" << date_create_ingame.c_str() << "', FROM_DAYS('" << _date << "'))";
					DB_Insert(&query3);

					c->minigoal++;
					if(c->minigoal >= _settings_client.network.cv_minigoals){
						CV_ClientMessage(MSG_MAX_QUESTS, ci->client_id);
					}

					CV_BroadcastMessage(MSG_QUEST_DONE, "ss", ci->client_name, DB_FindMiniGoal(id_mini_goal, MG_QUEST).c_str());
					CV_SendIRC(DB_LoadMessage(MSG_QUEST_DONE, "ss", ci->client_name, DB_FindMiniGoal(id_mini_goal, MG_QUEST).c_str()).c_str(), CLIENT_ID_SERVER, true, true);

					//save map for higher quests
					int level = DB_FindMiniGoal<int>(id_mini_goal, MG_LEVEL);
					if(level >= 8){
						CV_SaveGameWithDate(2);
					}
					break;
				}
			}
		}
	}
}

bool DB_DeleteMinigoalResult(uint player_id, uint id_minigoal)
{
	if (DB_Connected()) {
		Query query = conn.query("SELECT `point` FROM `ottd_mini_goal` WHERE `id_mini_goal` = '");
		query << id_minigoal << "'";
		int point_rem = DB_Get<int>(&query);

		if(point_rem != 0){
			Query query2 = conn.query("SELECT `id_company_game` FROM `ottd_client_goal` WHERE `id_client` = '");
			query2 << player_id << "' AND `id_mini_goal` = '" << id_minigoal << "'";
			uint id_cg = DB_Get<uint>(&query2);
			if(id_cg == 0) return false;

			Query query3 = conn.query("DELETE FROM `ottd_client_goal` WHERE `id_client` = '");
			query3 << player_id << "' AND `id_mini_goal` = '" << id_minigoal << "'";
			DB_Update(&query3);
			Query query4 = conn.query("UPDATE `ottd_company_game` SET `point` = `point` - ");
			query4 << point_rem << " WHERE `id_company_game` = '" << id_cg << "'";
			DB_Update(&query4);
			Query query5 = conn.query("UPDATE `ottd_game_company_client` SET `point` = `point` - ");
			query5 << point_rem << " WHERE `id_company_game` = '" << id_cg << "'";
			DB_Update(&query5);
			Query query6 = conn.query("UPDATE `ottd_client` SET `point` = `point` - ");
			query6 << point_rem << " WHERE `id_client` = '" << player_id << "'";
			DB_Update(&query6);
			return true;
		}
	}
	return false;
}

void DB_LoadGameStarts(int from_id)
{
	if (!DB_Connected()) return;
	Query query = conn.query("SELECT SUBSTR(`start_time`, 1, 5) AS `start` FROM `ottd_timetable` WHERE `id_server` = '");
	query << _settings_client.network.server_id << "' ORDER BY `start_time` ASC";

	if (StoreQueryResult res = query.store()) {
		StoreQueryResult::const_iterator it;
		std::string temp = DB_LoadMessage(MSG_GAMES_INFO) + " ";
		for (it = res.begin(); it != res.end(); ++it) {
			Row row = *it;
			std::string temp2 = (std::string)row["start"];
			if (it + 1 == res.end()) temp += temp2;
			else temp += temp2 + ",";
		}
		CV_ClientMessage(temp.c_str(), from_id);
	}
}

void DB_saveRank(uint16 player_id, int points, int rpoints, int credits, uint id_cg)
{
	if (player_id == 0 || !DB_Connected()) return; //player not logged in

	DB_UpdateGameCompanyClientAddPoints(id_cg, player_id, points, rpoints); //to game_company_client table
	DB_UpdateClientCredits(id_cg, player_id, credits);
	Query query = conn.query("UPDATE `ottd_client` SET `point` = `point` + '");
	query << points << "',`rpoint` = `rpoint` + '" << rpoints << "' WHERE `id_client` = '" << player_id << "' LIMIT 1";
	DB_Update(&query);
}

std::string DB_SaveClientGameClients(uint id_cg, CompanyByte c_index, Points points)
{
	if (DB_Connected() && id_cg != 0) {
		std::string names = "";
		bool first = true;
		for(int i = 0; i < points.players; i++){
			if(points.playerid[i] == 0) continue;  //only logged players
			DB_saveRank(points.playerid[i], points.point, points.ppoint[i], points.credits, id_cg);
			if (!first) names.append(", ");
			Query query = conn.query("SELECT `name` FROM `ottd_client` WHERE `ottd_client`.`id_client` = '");
			query << points.playerid[i] << "' LIMIT 1";
			names.append(DB_Get(&query));
			if(_settings_client.network.relative_rank){
				char rpoint[16];
				seprintf(rpoint, lastof(rpoint), " [ %i xp]", points.ppoint[i]);
				names.append(rpoint);
			}
			first = false;
		}
		const NetworkClientInfo *ci;
		FOR_ALL_CLIENT_INFOS(ci){
			if(ci->player_id != 0 || ci->client_playas != c_index) continue;
			if (!first) names.append(", ");
			names.append(ci->client_name);
			first = false;
		}
		//Players: {str}
		if(!first){
			return DB_LoadMessage(MSG_PLAYERS, "s", names.c_str());
		}
	}
	return "";
}

void DB_GetClientsIds(CompanyID companyid, Points *points)
{
	if (!DB_Connected()) return;
	Query query = conn.query("SELECT `id_client` FROM `ottd_client_game` WHERE `id_server` = '");
	query << _settings_client.network.server_id << "' AND `id_game` = '" << _game_id << "' AND `company_id` = '" << (int)companyid << "'";
	if (StoreQueryResult res = query.store()) {
		StoreQueryResult::const_iterator it;
		for (it = res.begin(); it != res.end(); ++it) {
			Row row = *it;
			int i = 0;
			bool in_array = false;
			for( ; i < points->players; i++){
				if(points->playerid[i] == (uint)row["id_client"]){ //break if id is already here
					in_array = true;
					break;
				}
			}
			if(in_array) continue;
			if(i >= 10) return; //too much players in company
			points->playerid[i] = (uint)row["id_client"]; //add new id
			points->players++;
		}
	}
}

Money DB_GetClientsAvgScore(uint player_id){
//return player's average goal value or time in seconds
	/* example query
SELECT FLOOR(AVG(`goal_value`)) AS `average` FROM (
	SELECT `ottd_company_game`.`goal_value`
	FROM `ottd_game`
	INNER JOIN `ottd_company_game` ON `ottd_game`.`id_game` = `ottd_company_game`.`id_game`
	INNER JOIN `ottd_game_company_client` ON `ottd_game_company_client`.`id_company_game` = `ottd_company_game`.`id_company_game` AND `ottd_game_company_client`.`id_client` = '654'
	WHERE `ottd_game`.`id_goal_random` = '112' AND `running` = '0' AND `ottd_game`.`ending_date` IS NOT NULL AND `ottd_company_game`.`killed` != '1'
	ORDER BY `ottd_company_game`.`date_create` DESC LIMIT 10
) as `alias`
*/
	if (!DB_Connected()) return 0;
	int limit = 10;
	Query query = conn.query("SELECT FLOOR(AVG(`goal_value`)) AS `average` FROM (SELECT ");
	if(_settings_client.network.goal_value == 0 || _settings_client.network.use_timetable){
		query << "`ottd_company_game`.`goal_value`";
	}
	else{
		query << "(`ottd_company_game`.`date_update` - `ottd_company_game`.`date_create`) AS `goal_value`";
	}
	query << " FROM `ottd_game` INNER JOIN `ottd_company_game` ON `ottd_game`.`id_game` = `ottd_company_game`.`id_game` INNER JOIN `ottd_game_company_client` ON `ottd_game_company_client`.`id_company_game` = `ottd_company_game`.`id_company_game` AND `ottd_game_company_client`.`id_client` = '";
	query << player_id << "' WHERE `ottd_game`.`id_goal_random` = '" << (int)_id_goal_random << "' AND `running` = '0' AND `ottd_game`.`ending_date` IS NOT NULL AND `ottd_company_game`.`killed` != '1' ORDER BY `ottd_company_game`.`date_create` DESC LIMIT " << limit << ") AS `alias`";
	return (Money)DB_Get<int64>(&query);
}

uint DB_GetGameAvgTime(){
/* example query
SELECT FLOOR(AVG(`goaltime`)) AS `avgtime` FROM (
SELECT (`ottd_company_game`.`date_update` - `ottd_company_game`.`date_create`) AS goaltime FROM `ottd_game`
INNER JOIN `ottd_company_game` ON `ottd_company_game`.`id_game` = `ottd_game`.`id_game`
WHERE `running` = '0' AND `ottd_game`.`ending_date` IS NOT NULL AND `ottd_company_game`.`killed` != '1' AND `ottd_company_game`.`goal_value` > `ottd_game`.`goal_value`  AND `ottd_game`.`id_goal_type` = '23' AND `ottd_game`.`landscape` = '0' AND `ottd_game`.`start_date` = '1990-01-01' AND `ottd_game`.`game_length_years` = '24' AND `ottd_game`.`game_mode` = '0'
ORDER BY `ottd_game`.`id_game` DESC LIMIT 50) AS `alias`
*/
	if (!DB_Connected()) return 0;
	int limit = 50;
	Query query = conn.query("SELECT FLOOR(AVG(`goaltime`)) AS `avgtime` FROM (SELECT (`ottd_company_game`.`date_update` - `ottd_company_game`.`date_create`) AS goaltime FROM `ottd_game` INNER JOIN `ottd_company_game` ON `ottd_company_game`.`id_game` = `ottd_game`.`id_game` WHERE `ottd_game`.`id_goal_random` = '");
	query << (int)_id_goal_random << "' AND `running` = '0' AND `ottd_game`.`ending_date` IS NOT NULL AND `ottd_company_game`.`killed` != '1' AND `ottd_company_game`.`goal_value` > `ottd_game`.`goal_value` ORDER BY `ottd_game`.`id_game` DESC LIMIT " << limit << ") AS `alias`";
	return (Money)DB_Get<uint>(&query);
}

/* LOGIN COMMANDS */
void DB_Register(char * name, char * pass)
{
	if (name != NULL && pass != NULL) {
		//conn.select_db(_settings_client.network.db_name2);
		Query query = conn.query("INSERT INTO `web_users` (`uid`, `name`, `pass`, `mail`, `created`, `status`) VALUES (NULL, ");
		query << quote << name << ", " << quote << md5_sum(pass) << ", '', UNIX_TIMESTAMP(), '1')";
		DB_Insert(&query);
		//conn.select_db(_settings_client.network.db_name);
	}
}
/* Gets player ID by IP */
int DB_GetPlayerID(NetworkClientInfo *ci, char newname[NETWORK_CLIENT_NAME_LENGTH])
{
	int client_id = 0;
	int id_IP = 0;
	if (DB_Connected()) {
		client_id = DB_GetClientID(newname);
		if (client_id == VALID_USER) return VALID_USER; //name is only in web_db
		else if (client_id == INVALID_USER) return INVALID_USER; //name is not in db
		else { //we have this name
			id_IP = DB_GetIPID(ci); //get ip id
			if (id_IP != 0) {
				Query query = conn.query("SELECT `id_ip` FROM `ottd_client_ip` WHERE `id_ip` = '");
				query << id_IP << "' AND `id_client` = '" << client_id << "' LIMIT 1";
				uint temp = DB_Get<uint>(&query);
				if (temp > 0) {
					DB_UpdateUseClientIp(temp, client_id);//update use of IPid
					return client_id;
				}
			}
			return VALID_USER;
		}
	}
	return INVALID_USER;
}
/* gets client ID by name from client table */
int DB_GetClientID(char * name)
{
	if (DB_Connected()) {
		int web_id = DB_GetClientIDfromWeb(name);
		if(web_id == INVALID_USER) return INVALID_USER;
		Query query = conn.query("SELECT `id_client` FROM `ottd_client` WHERE `id_web_user` = '");
		query << web_id << "' AND `locked` != '1' LIMIT 1";
		int id_client = DB_Get<int>(&query);
		if (id_client != INVALID_CLIENT) return id_client;
		else return VALID_USER;
	}
	return INVALID_USER;
}
std::string DB_GetClientCountryCode(const char * ip){
	Query query = conn.query("SELECT `country_code` FROM `ottd_ip2country` INNER JOIN `ottd_ip2countries` ON `ottd_ip2country`.`cid` = `ottd_ip2countries`.`cid` WHERE `begin_ip_num` <= INET_ATON('");
	query << ip << "') ORDER BY `id` DESC LIMIT 1"; //AND `end_ip_num` >= INET_ATON('" << ip << "')
	return DB_Get(&query);
}
std::string DB_GetClientCountry(const char * ip){
	if (!DB_Connected() || StrEmpty(ip)) return "<unknown>";
	Query query = conn.query("SELECT `country_name` FROM `ottd_ip2country` INNER JOIN `ottd_ip2countries` ON `ottd_ip2country`.`cid` = `ottd_ip2countries`.`cid` WHERE `begin_ip_num` <= INET_ATON('");
	query << ip << "') ORDER BY `id` DESC LIMIT 1";
	std::string country = DB_Get(&query);
	if(country == "") return "<unknown>";
	return "<" + country + ">";
}
int DB_CompClientPass(int from_id, char * name, char * pass)
{ //0 no, id client yes
	if (!DB_Connected()) return INVALID_USER;
	int temp_webID = INVALID_USER;
	temp_webID = DB_CompClientPassFromWeb(name, pass);
	if (temp_webID == INVALID_USER) return INVALID_USER;

	Query query = conn.query("SELECT `id_client` FROM `ottd_client` WHERE `id_web_user` = '");
	query << temp_webID << "' LIMIT 1";
	uint id_client = DB_Get<uint>(&query);
	//we have client in web table and not in ottd table -> create new
	if(id_client == INVALID_CLIENT) return DB_InsertClient(from_id, temp_webID, name);
	return id_client;
}
/* gets user id from user table, 0=not found, else uid*/
int DB_GetClientIDfromWeb(char * name)
{
	if (!DB_Connected()) return 0;
	//conn.select_db(_settings_client.network.db_name2);
	Query query = conn.query("SELECT `uid` FROM `web_users` WHERE `name` = ");
	query << quote << name << " AND `status`='1' LIMIT 1";
	int temp = DB_Get<int>(&query);
	//conn.select_db(_settings_client.network.db_name);
	return temp;
}
int DB_CompClientPassFromWeb(char * name, char * pass)
{//0 no, id client yes
	if (!DB_Connected()) return INVALID_USER;
	//conn.select_db(_settings_client.network.db_name2);
	Query query = conn.query("SELECT `uid` FROM `web_users` WHERE `name` = ");
	query << quote << name << " AND `pass` = " << quote << md5_sum(pass) << " AND `status`='1' LIMIT 1";
	int temp = DB_Get<int>(&query);
	//conn.select_db(_settings_client.network.db_name);
	return temp;
}
int DB_GetIPID(NetworkClientInfo * ci)
{//get ip id
	Query query = conn.query("SELECT `id_ip` FROM `ottd_ip` WHERE `ip` = ");
	query << quote << NetworkClientSocket::GetByClientID(ci->client_id)->GetClientIP() << " LIMIT 1";
	return DB_Get<int>(&query);
}
int DB_InsertIP(NetworkClientInfo * ci)
{
	return DB_InsertIP(CV_GetClientIP(ci->client_id));
}
int DB_InsertIP(const char * ip)
{
	std::string country_code = DB_GetClientCountryCode(ip);

	Query query = conn.query("INSERT INTO `ottd_ip` (`id_ip`, `exclude`, `ip`, `date_create`, `country`) VALUES (NULL, '0', ");
	query << quote << ip << ", UNIX_TIMESTAMP(), " << quote << country_code << ")";
	return DB_Insert(&query);
}
uint DB_InsertIPtoClient(int id_IP, int id_client)
{
	if (id_IP == 0 || id_client == 0) return 0;
	Query query = conn.query("INSERT INTO `ottd_client_ip` (`id_ip`, `id_client`, `date_create`, `date_use`) VALUES ('");
	query << id_IP << "', '" << id_client << "', UNIX_TIMESTAMP(), UNIX_TIMESTAMP())";
	return DB_Insert(&query);
}
int DB_InsertClient(int from_id, int id_web_user, const char * name)
{
	std::string country_code = DB_GetClientCountryCode(CV_GetClientIP(from_id));

	Query query2 = conn.query("INSERT INTO `ottd_client` (`id_client`, `id_web_user`, `date_create`, `point`, `rpoint`, `locked`, `country_ip`, `name`) VALUES (NULL, '");
	query2 << id_web_user << "', UNIX_TIMESTAMP(), '0', '1000', '0', " << quote << country_code << ", " << quote << name << ")";
	return DB_Insert(&query2);
}
const char * CV_GetClientIP(int from_id){
	return NetworkClientSocket::GetByClientID((ClientID)from_id)->client_address.GetHostname();
}
/*
 Loads settings from DB
 First loads from server -> checks for use_timetable
  if 1 -> loads timetables -> checks if id_goal_type is random first for timetable then server
       -> if 1 for timetable -> loads from goal_random, if 0 but 1 for server -> loads from goal_random, else OK
       -> if 0 for timetable, but 1 for server, loads from goal_random, else OK
   -> if 0 -> checks server if id_goal_type is random, if 1 -> loads goal_random, else OK
*/
void DB_LoadNewGame()
{
	_db_id_random = 0;
	_db_id_timetable = 0;
	_id_goal_random = 0;
	_id_newgrf_set = 0;
	_id_gamescript = 0;
	_mode_industry = 0;
	_next_game_msg = true;

	if (!DB_Connected()) return;

	if(_settings_client.network.random_town_names) DB_LoadTownNames();

	ScanNewGRFFiles(NULL);
	ClearGRFConfigList(&_grfconfig_newgame);

	Row row; //declare here, as we need it in this scope
	Query query = conn.query("SELECT * FROM `ottd_server` WHERE `id_server` = '");
	query << _settings_client.network.server_id << "' LIMIT 1";
	if (StoreQueryResult res = query.store()) {
		StoreQueryResult::const_iterator it;
		for (it = res.begin(); it != res.end(); ++it) {
			row = *it;
			//server settings
			DB_LoadGameSettingServer(row);
			DB_LoadGameSettingServerTimetable(row);
			DB_LoadGameSettingServerRandom(row);
			DB_LoadGameSettingCommon(row);
			if (_settings_client.network.goal >= 90) { //random goal
				_db_id_random = _settings_client.network.goal;
				SetBit(_db_id_random, 15); //flag that random is from server table
				if(row["id_next_goal_random"] != mysqlpp::null){
					_id_goal_random = (uint16)row["id_next_goal_random"]; //save next goal
				}
			}
			break;
		}
	}
	if (_settings_client.network.use_timetable) {
		Query query2 = conn.query("SELECT *, TIME_TO_SEC(TIMEDIFF(`start_time`, CURTIME())) AS `starttime`, TIME_TO_SEC(TIMEDIFF(`end_time`, `start_time`)) AS `game_time` FROM `ottd_timetable` WHERE `id_server` = '");
		query2 << _settings_client.network.server_id << "' ORDER BY IF(`start_time` >= NOW(), `start_time`, `start_time` + '240000') LIMIT 1";
		if (StoreQueryResult res = query2.store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				row = *it;
				_db_id_timetable = (uint16)row["id_timetable"]; //id timetable nxg
				DB_LoadGameSettingTimetable(row);
				DB_LoadGameSettingServerTimetable(row);
				DB_LoadGameSettingCommon(row);
				if (_settings_client.network.goal >= 90) { //random goal, /timetable random has higher priority
					_db_id_random = _settings_client.network.goal;
					if(row["id_next_goal_random"] != mysqlpp::null){
						_id_goal_random = (uint16)row["id_next_goal_random"];
					}
				}
				break;
			}
		}
	}

	if (_db_id_random >= 90) { //random goal
		if(HasBit(_db_id_random, 15)){  //use random from server
			ClrBit(_db_id_random, 15);	//restore server id_goal_type
			_db_id_timetable = 0; //no need to update timetable
		}

		//id_random in DB > 190 means we dont want to change id_next_goal, real id_random is -100
		bool fixed_next_goal = false;
		if(_db_id_random > 190){
			fixed_next_goal = true;
			_db_id_random -= 100;
		}

		if (_id_goal_random == 0) {
			_id_goal_random = DB_Pick_next_goal();
		}
		//pick game setup for id_random and id_goal_random
		Query query2 = conn.query("SELECT * FROM `ottd_goal_random` WHERE `id_random` = '");
		query2 << _db_id_random << "' AND `id_goal_random` = '" << (int)_id_goal_random << "' AND `enable` = 1 LIMIT 1";
		if (StoreQueryResult res2 = query2.store()) {
			StoreQueryResult::const_iterator it2;

			Row row2;
			//if bad id_random and id_goal_random combination, pick randomly correct one
			if(res2.empty()){
				_id_goal_random = DB_Pick_next_goal();
				Query query22 = conn.query("SELECT * FROM `ottd_goal_random` WHERE `id_random` = '");
				query22 << _db_id_random << "' AND `id_goal_random` = '" << (int)_id_goal_random << "' AND `enable` = 1 LIMIT 1";
				if (StoreQueryResult res22 = query22.store()) {
					if(!res22.empty()){
						StoreQueryResult::const_iterator it22;
						it22 = res22.begin();
						row2 = *it22;
					}
				}
			}
			else{
				it2 = res2.begin();
				row2 = *it2;
			}
			//load common, overwrite with goal_random where not null
			if(!row2.empty()){
				DB_LoadGameSettingCommon(row2);
				DB_LoadGameSettingServerRandom(row2);
			}
		}
		//fix back
		if(fixed_next_goal){
			_db_id_random += 100;
		}
	}

	_settings_client.network.restart_game_year = 0;

	//set target
	//game has defined goal in DB
	if(_settings_client.network.goal_value != 0){
		_target_goal = (Money)_settings_client.network.goal_value;
	}
	//if not, use calculated target
	else if (_settings_client.network.game_length_years != 0){
		_target_goal = DB_GetAvgScore((int)_id_goal_random);
	}
	//no target
	else{
		_target_goal = 0;
	}

	//default minimum targets for various goals to prevent overpowered rewards when target is too low
	Money min_default = 0;
	switch(_settings_client.network.goal){
		case CV:
			min_default = 10000000; break;
		case INCOME:
			min_default = 5000000; break;
		case CITYBUILDER:
		case CITYBUILDERGS:
			min_default = 5000; break;
	}
	if(_target_goal < min_default) _target_goal = min_default;

	_settings_client.network.gs_goal_value = (uint)_target_goal;

	DB_LoadGRFs();
	DB_LoadGameScriptSettings();
	_citybuilder = (_settings_client.network.goal == CITYBUILDER || _settings_client.network.goal == CITYBUILDERGS) ? true : false;
}

void DB_LoadGameScriptSettings()
{
	if(_id_gamescript == 0) return;
	Query query = conn.query("SELECT `gs_name`, `gs_settings` FROM `ottd_gamescript` WHERE `id_gs` = '");
	query << (int)_id_gamescript << "'";
	Row row = DB_GetRow(&query);
	if(row.empty()) return;
	if(row["gs_name"] == mysqlpp::null) return;

	GameConfig *config = GameConfig::GetConfig(GameConfig::SSS_FORCE_NEWGAME);
	config->Change(row["gs_name"].c_str());
	if (!config->HasScript()) return;
	if(row["gs_settings"] != mysqlpp::null){
		config->StringToSettings(row["gs_settings"].c_str());
	}
}

void DB_LoadGameSettingServerTimetable(Row row)
{
	if (row["restart_type"] != mysqlpp::null) {
		_restart = (RestartTypes)(int)row["restart_type"];
	}
	if (row["map_x"] != mysqlpp::null) {
		_settings_game.game_creation.map_x = (uint)row["map_x"];
		_settings_newgame.game_creation.map_x = (uint)row["map_x"];
	}
	if (row["map_y"] != mysqlpp::null) {
		_settings_game.game_creation.map_y = (uint)row["map_y"];
		_settings_newgame.game_creation.map_y = (uint)row["map_y"];
	}
}

void DB_LoadGameSettingServerRandom(Row row)
{
	if (row["extra_tree_placement"] != mysqlpp::null) {
		_settings_newgame.construction.extra_tree_placement = (uint8)row["extra_tree_placement"];
		_settings_game.construction.extra_tree_placement = (uint8)row["extra_tree_placement"];
	}
	if (row["number_towns"] != mysqlpp::null) {
		_settings_newgame.difficulty.number_towns = (uint8)row["number_towns"];
		_settings_game.difficulty.number_towns = (uint8)row["number_towns"];
	}
	if (row["custom_town_number"] != mysqlpp::null) {
		_settings_newgame.game_creation.custom_town_number = (uint16)row["custom_town_number"];
		_settings_game.game_creation.custom_town_number = (uint16)row["custom_town_number"];
	}
	if (row["number_industries"] != mysqlpp::null) {
		_settings_newgame.difficulty.industry_density = (uint8)row["number_industries"];
		_settings_game.difficulty.industry_density = (uint8)row["number_industries"];
	}
	if (row["max_loan"] != mysqlpp::null) {
		_settings_newgame.difficulty.max_loan = (uint32)row["max_loan"];
		_settings_game.difficulty.max_loan = (uint32)row["max_loan"];
	}
	if (row["weight_multiplier"] != mysqlpp::null) {
		_settings_newgame.vehicle.freight_trains = (uint8)row["weight_multiplier"];
		_settings_game.vehicle.freight_trains = (uint8)row["weight_multiplier"];
	}
	if (row["cb_distance_check"] != mysqlpp::null) {
		_settings_client.network.cb_distance_check = (uint8)row["cb_distance_check"];
	}
	if(row["id_gs"] != mysqlpp::null) {
		_id_gamescript = (uint8)row["id_gs"];
	}
}

void DB_LoadGameSettingCommon(Row row)
{
	if (row["id_goal_type"] != mysqlpp::null) {
		_settings_client.network.goal = (int)row["id_goal_type"];
	}
	if (row["id_newgrf_set"] != mysqlpp::null) {
		_id_newgrf_set = (uint)row["id_newgrf_set"];
	}
	if (row["goal_value"] != mysqlpp::null) {
		_settings_client.network.goal_value = (int64)row["goal_value"];
	}
	if (row["sub_goal"] != mysqlpp::null) {
		_settings_client.network.subgoal = (int)row["sub_goal"];
	}
	if (row["start_year_ingame"] != mysqlpp::null) {
		_settings_game.game_creation.starting_year = (int)row["start_year_ingame"];
		_settings_newgame.game_creation.starting_year = (int)row["start_year_ingame"];
	}
	if (row["game_length_years"] != mysqlpp::null){
		_settings_client.network.game_length_years = (uint16)row["game_length_years"];
	}
	if (row["landscape_type"] != mysqlpp::null) {
		_settings_game.game_creation.landscape = (uint8)row["landscape_type"];
		_settings_newgame.game_creation.landscape = (uint8)row["landscape_type"];
	}
	if (row["terrain_type"] != mysqlpp::null) {
		_settings_newgame.difficulty.terrain_type = (uint8)row["terrain_type"];
		_settings_game.difficulty.terrain_type = (uint8)row["terrain_type"];
	}
	if (row["quantity_sea_lakes"] != mysqlpp::null) {
		_settings_newgame.difficulty.quantity_sea_lakes = (int)row["quantity_sea_lakes"];
		_settings_game.difficulty.quantity_sea_lakes = (int)row["quantity_sea_lakes"];
	}
	if (row["tgen_smoothness"] != mysqlpp::null) {
		_settings_newgame.game_creation.tgen_smoothness = (uint8)row["tgen_smoothness"];
		_settings_game.game_creation.tgen_smoothness = (uint8)row["tgen_smoothness"];
	}
	if (row["variety"] != mysqlpp::null) {
		_settings_newgame.game_creation.variety = (uint8)row["variety"];
		_settings_game.game_creation.variety = (uint8)row["variety"];
	}
}

void DB_LoadGameSettingServer(Row row)
{
	if (row["use_timetable"] != mysqlpp::null) {
		_settings_client.network.use_timetable = (bool)row["use_timetable"];
	}
	if (row["vehicle_breakdowns"] != mysqlpp::null) {
		_settings_newgame.difficulty.vehicle_breakdowns = (int)row["vehicle_breakdowns"];
		_settings_game.difficulty.vehicle_breakdowns = (int)row["vehicle_breakdowns"];
	}
	if (row["minigoal"] != mysqlpp::null) {
		_settings_client.network.cv_minigoals = (uint8)row["minigoal"];
	}
	if (row["max_houses"] != mysqlpp::null) {
		_settings_client.network.cv_max_houses = (uint)row["max_houses"];
	}
	if (row["private_factories"] != mysqlpp::null) {
		_settings_client.network.private_factories = (bool)row["private_factories"];
	}
	if (row["buy_company"] != mysqlpp::null) {
		_settings_client.network.buy_company = (int)row["buy_company"];
	}
	if (row["max_companies"] != mysqlpp::null) {
		_max_comp = (uint)row["max_companies"];
	}
	if (row["server_name"] != mysqlpp::null) {
		seprintf(_settings_client.network.server_name, lastof(_settings_client.network.server_name), "%s", ((std::string)row["server_name"]).c_str());
	}
	if (row["max_terraform"] != mysqlpp::null) { //max at once
		_settings_game.construction.terraform_frame_burst = (uint)row["max_terraform"];
		_settings_newgame.construction.terraform_frame_burst = (uint)row["max_terraform"];
	}
	if (row["terraform_per_month"] != mysqlpp::null) { //additional per month
		_settings_game.construction.terraform_per_64k_frames = (uint)row["terraform_per_month"] * 31;
		_settings_newgame.construction.terraform_per_64k_frames = (uint)row["terraform_per_month"] * 31;
	}
	if (row["max_clear"] != mysqlpp::null) {
		_settings_game.construction.clear_frame_burst = (uint)row["max_clear"];
		_settings_newgame.construction.clear_frame_burst = (uint)row["max_clear"];
	}
	if (row["clear_per_month"] != mysqlpp::null) {
		_settings_game.construction.clear_per_64k_frames = (uint)row["clear_per_month"] * 31;
		_settings_newgame.construction.clear_per_64k_frames = (uint)row["clear_per_month"] * 31;
	}
	if (row["saveme"] != mysqlpp::null) {
		_settings_client.network.saveme = (int)row["saveme"];
	}
	if (row["allow_resetme"] != mysqlpp::null) {
		_settings_client.network.allow_resetme = (bool)row["allow_resetme"];
	}
	if (row["gameruns_limit"] != mysqlpp::null) {
		_settings_client.network.game_runs = (int)row["gameruns_limit"];
	}

	if (!_settings_client.network.use_timetable) { //if not using timetable, start in 3 minutes
		_start_time = time(0) + 180;
		_end_time = _start_time + 10800; //set end to 3h after start even in non timetable games - just in case
	}
}

void DB_LoadGameSettingTimetable(Row row)
{//new game
	_start_time = (time_t)row["starttime"];
	_end_time = (time_t)row["game_time"]; //relative, not absolute
	if(_start_time < 0) _start_time += 86400; //if negative, add one day
	if(_end_time   < 0) _end_time   += 86400; //if negative, add one day
	_start_time += time(0);
	_end_time += _start_time;
}

void DB_Next_goal(){
	if (!DB_Connected()) return;
	if(_db_id_random == 0){ //if no next random goal, set NULL to next goal column
		Query query = conn.query("UPDATE `ottd_server` SET `id_next_goal_random` = NULL");
		query <<  " WHERE `id_server` = '" << _settings_client.network.server_id << "';";
		DB_Update(&query);
		if(_db_id_timetable){
			Query query2 = conn.query("UPDATE `ottd_timetable` SET `id_next_goal_random` = NULL");
			query2 << " WHERE `id_timetable` = '" << _db_id_timetable << "';";
			DB_Update(&query2);
		}
		return;
	}
	//if no random, or fixed random, do not update next goal
	if(_db_id_random > 190 || (_db_id_random == 0 && _db_id_timetable == 0)) return;

	int id_next_goal = (int)DB_Pick_next_goal();
	if(id_next_goal == 0) return;
	//update server or timetable
	if(_db_id_timetable == 0) {
		Query query21 = conn.query("UPDATE `ottd_server` SET `id_next_goal_random` = '");
		query21 << id_next_goal << "' WHERE `id_server` = '" << _settings_client.network.server_id << "';";
		DB_Update(&query21);
	}
	else {
		Query query22 = conn.query("UPDATE `ottd_timetable` SET `id_next_goal_random` = '");
		query22 << id_next_goal << "' WHERE `id_timetable` = '" << _db_id_timetable << "'";
		DB_Update(&query22);
	}
}

uint16 DB_Pick_next_goal(){
/* original query
SELECT `id_goal_random`, `chance`, @sum:=@sum+`chance` as `sum`, @randomsum FROM `ottd_goal_random`,
(SELECT @sum:=0) AS `sum`,
(SELECT @randomsum:=(SELECT (FLOOR(SUM(`chance`) * rand())) AS `sance` FROM `ottd_goal_random` WHERE `id_random` ='99' AND `enable` = 1)) AS `randomsum`
WHERE `id_random` = '99' AND `enable` = 1 AND @sum < @randomsum
ORDER BY `sum` DESC LIMIT 1
*/
	//pick id_random for next game in one query, where it compares random sum from total chances to running sum made by adding chances one by one
	Query query = conn.query("SELECT `id_goal_random`, @sum:=@sum+`chance` AS `sum` FROM `ottd_goal_random`, (SELECT @sum:=0) AS `sum`, (SELECT @randomsum:=(SELECT (FLOOR(SUM(`chance`) * RAND())) AS `sance` FROM `ottd_goal_random` WHERE `id_random` ='");
	query << _db_id_random << "' AND `enable` = 1)) AS `randomsum` WHERE `id_random` = '";
	query << _db_id_random << "' AND `enable` = 1 AND @sum < @randomsum ORDER BY `sum` DESC LIMIT 1";
	return DB_Get<uint16>(&query, "id_goal_random");
}

//`newgrf_id`, `comment`, `param1`, `param2`, `param3`, `param4`, `param5`, `param6`, `param7`, `param8`, `param9`, `param10`, `param11`, `param12`, `param13`, `param14`, `param15`, `param16`, `param17`, `param18`, `param19`, `param20`, `param21`, `param22`
void DB_LoadGRFs()
{
	if (DB_Connected()) {
		Query query = conn.query("SELECT param1,param2,param3,param4,param5,param6,param7,param8,param9,param10,newgrf_id,comment FROM `ottd_newgrf_server` INNER JOIN `ottd_newgrf` ON `ottd_newgrf`.`id_newgrf` = `ottd_newgrf_server`.`id_newgrf` ");
		query << " AND (`ottd_newgrf`.`landscape`='99' OR `ottd_newgrf`.`landscape`='" << (uint)_settings_game.game_creation.landscape << "') WHERE `id_newgrf_set` = '" << _id_newgrf_set << "' ORDER BY `order` ASC LIMIT 0, 20";
		//returns: id_newgrf_set, id_newgrf, order, info, id_newgrf, landscape, newgrf_id, comment, params(22)...
		if (UseQueryResult res = query.use()) {
			uint32 id = 0;
			while (Row row = res.fetch_row()){
				id = row["newgrf_id"];
				const GRFConfig *grf = FindGRFConfig(BSWAP32(id), FGCM_NEWEST);
				if(grf == NULL){
					DEBUG(console, 0, "NewGRF not found %s  %i", ((std::string)row["comment"]).c_str(), id);
					continue; //skip if desired NEWGRF not found
				}
				GRFConfig **tail = &_grfconfig_newgame;
				while (*tail != NULL){
					tail = &(*tail)->next;
				}
				CopyGRFConfigList(tail, grf, false);
				(*tail)->next = NULL;
				for(uint i = 0; i < 10; i++){ //first param is at index [0] of the row array
					if (row[i] == mysqlpp::null) break;
					(*tail)->param[i] = (uint)row[i];
					(*tail)->num_params++;
				}

				if     (id == 0x4D656F91) _mode_industry = 1; // 1298493329L  ECS
				else if(id == 0xF1250005) _mode_industry = 2; // 4045733893L  FIRS
				else if(id == 0x56420303) _mode_industry = 3; // 1447166723L  YETI
			}
		}
	}
}
void DB_LoadCBreq(){
	if (_citybuilder && DB_Connected()) {
		uint ids = 99; //original cargo set, mask to pick up correct CB requirements
		if(_mode_industry == 1) ids = 98; //ecs
		else if(_mode_industry == 2) ids = 97; //firs
		else if(_mode_industry == 3) ids = 96; //yeti
		CB_ResetTownRequirements();

		Query query = conn.query("SELECT `cargo`, `req`, `from`, `decay` FROM `ottd_citybuilder` WHERE (`landscape` = '99' OR `landscape` = '");
		query << (uint)_settings_game.game_creation.landscape << "') AND (`id_server` ='" << _settings_client.network.server_id << "' OR `id_server` ='" << ids << "') ORDER BY `id_server` DESC, `landscape` DESC";
		if (UseQueryResult res = query.use()){
			while (Row row = res.fetch_row()){
				CB_SetTownDemands((CargoID)row["cargo"], (uint)row["req"], (uint)row["from"], (uint)row["decay"]);
			}
		}
		CB_SortCargoesByFrom();
	}
}

void DB_LoadTownNames()
{
	if (!DB_Connected()) return;
	Query query = conn.query("SELECT `id_town_name` FROM `ottd_town_name` WHERE `enable`='1' ORDER BY RAND() LIMIT 1");
	uint8 tnames = DB_Get<uint8>(&query);
	_settings_newgame.game_creation.town_name = tnames;
	_settings_game.game_creation.town_name = tnames;
}
void DB_ClearOldLogs()
{  //delete month old logs
	if (DB_Connected()) {
		Query query = conn.query("DELETE FROM `ottd_log` WHERE `time` < (UNIX_TIMESTAMP() - 2592000)");
		DB_Update(&query);
	}
}
uint DB_AddCompany(char * company_name)
{
	Query query = conn.query("INSERT INTO `ottd_company` (`id_company`, `name`, `date_create`) VALUES (NULL, ");
	query << quote << company_name << ", UNIX_TIMESTAMP())";
	return DB_Insert(&query);
}
uint DB_GetCompanyID(char * company_name)
{
	Query query = conn.query("SELECT `id_company` FROM `ottd_company` WHERE `name` = ");
	query << quote << company_name << " LIMIT 1";
	return DB_Get<uint>(&query);
}
uint DB_AddCompanyGame(uint company_id, Company *c)
{
	Query query = conn.query("INSERT INTO `ottd_company_game` (`id_company_game`, `id_company`, `id_game`, `company_id`, `start_year`, `stop_year`, `money`, `income`, `value`, `performance`, `killed`, `date_create`, `date_create_ingame`, `date_update`, `point`, `max_client`)VALUES (NULL,'");
	query << company_id << "', '" << _game_id << "', '" << (uint)c->index << "', '" << (int)c->inaugurated_year << "', NULL, NULL, NULL, NULL, NULL, '0', UNIX_TIMESTAMP(), FROM_DAYS('" << _date << "'), UNIX_TIMESTAMP(), '0', '1')";
	return DB_Insert(&query);
}
void DB_UpdateCompanyGameID(uint company_id, Company *c)
{
	Query query = conn.query("UPDATE `ottd_company_game` SET `id_company` = '");
	query << company_id << "' WHERE `id_company_game` = '" << c->idcompany << "' AND `killed` != '1'";
	DB_Update(&query);
}
void DB_UpdateGameRunning(bool running)
{
	uint specCount = 0;
	uint count = 0;
	const NetworkClientInfo *ci;
	FOR_ALL_CLIENT_INFOS(ci) {
		if(ci->client_id == CLIENT_ID_SERVER) continue;
		if(ci->client_playas == COMPANY_SPECTATOR) specCount++;
		count++;
	}
	Query query = conn.query("UPDATE `ottd_game` SET");
	if(!running) query << " `running` = '0', `ending_date` = FROM_DAYS('" << _date << "'),";
	query << " `actual_date` = FROM_DAYS('" << _date << "'), `date_modif` = UNIX_TIMESTAMP(), `companies` = '" << CV_ActiveCompanyCount() << "', `spectators` = '" << specCount << "', `clients` = '" << count << "' WHERE `id_game` = '" << _game_id << "'";
	DB_Update(&query);
}

void DB_UpdateGameLaunch()
{
	Query query = conn.query("UPDATE `ottd_game` SET `date_launch` = UNIX_TIMESTAMP() WHERE `id_game` = '");
	query << _game_id << "'";
	DB_Update(&query);
}

void DB_UpdateCompanyGameKilled(uint id_company_game, bool killed)
{//kill company
	Query query = conn.query("UPDATE `ottd_company_game` SET `killed` = '");
	query << (int)(killed ? 1 : 0) << "', `stop_year` = '" << (int)_cur_year << "', `date_update` = UNIX_TIMESTAMP() WHERE `id_company_game` = '" << id_company_game << "' AND `killed` != '1'";
	DB_Update(&query);
}
void DB_UpdateCompanyGameAddPoints(uint id_company_game, int points)
{
	if (DB_Connected()) {
		Query query2 = conn.query("UPDATE `ottd_company_game` SET `point` = `point` + '");
		query2 << points << "' WHERE `id_company_game` = '" << id_company_game << "' AND `killed` != '1'";
		DB_Update(&query2);
	}
}
void DB_UpdateGameCompanyClientAddPoints(uint id_company_game, uint player_id, int points, int rpoints)
{
	Query query = conn.query("INSERT INTO `ottd_game_company_client` (`id_client`, `id_company_game`, `point`, `rpoint`, `date_update`) VALUES ('");
	query << player_id << "', '" << id_company_game << "', '" << points << "', '" << rpoints << "', UNIX_TIMESTAMP())";
	query << " ON DUPLICATE KEY UPDATE `point` = `point` + '" << points << "', `rpoint` = `rpoint` + '" << rpoints << "', `date_update`=UNIX_TIMESTAMP()";
	DB_Update(&query);
}
void DB_UpdateClientCredits(uint id_company_game, uint player_id, int credits)
{
	if(credits == 0) return;
	Query query = conn.query("INSERT INTO `ottd_client_credits` (`id_client`, `id_company_game`, `credits`, `date_added`, `action`) VALUES ('");
	query << player_id << "', '" << id_company_game << "', '" << credits << "', UNIX_TIMESTAMP(), 'G')";
	DB_Update(&query);
}
void DB_InsertGame()
{
	char q[1024];

	Query query = conn.query("UPDATE `ottd_game` SET `running` = '0' WHERE `id_server` = '");
	query << _settings_client.network.server_id << "' AND `running` != '0'";
	DB_Update(&query);

	/*
	VAL	GLY	TT	GV	|	GB	TB	base
	0x	0  	0  	 0	|	x 	x	no end
	1G	0  	0  	 1	|	1 	0	goal
	2T	0  	1  	 0	|	0 	1	time
	3T	0  	1  	 1	|	1/0	1	<time> or goal
	4T	1  	0  	 0	|	0 	1	time
	5G	1  	0  	 1	|	1/0	1	<goal> or time
	6T	1  	1  	 0	|	0 	1	time
	7T	1  	1  	 1	|	1/0 1	<time> or goal

	game types
	goal based game - game ends when goal is reached
	time based - game ends when time runs out
	enum GameEndType {
		GOAL_VALUE = 0,    //game can end when goal is reached
		TIMETABLE,         //game ends when real time runs out
		GAME_LENGTH_YEARS, //games ends when game time runs out
	}
	*/
	int end_type = 0;
	if(_settings_client.network.goal_value != 0) SetBit(end_type, 0);
	if(_settings_client.network.game_length_years != 0)	SetBit(end_type, 2);
	if(_settings_client.network.use_timetable) SetBit(end_type, 1);
	switch(end_type){
		//goal based
		case 1:
		case 5:
			end_type = 1;
			break;
		//time based
		case 2:
		case 3:
		case 4:
		case 6:
		case 7:
			end_type = 0;
			break;
		//endless, maybe set restart_year here
		case 0:
		default:
			end_type = -1;
			break;
	}

	/* game modes - _cv_game_mode
	  bit value : meaning
	- 0     1   : blitz
	- 1     2   : ECS
	- 2     4   : FIRS
	- 3     8   : event
	- 4    16   : YETI
	combinations by disjunction and multiplying with powers of 2
	*/

	_cv_game_mode = (_settings_client.network.blitz_mode ? 1 : 0) + 8 * (_settings_client.network.special_event ? 1 : 0);
	if(_mode_industry == 1) _cv_game_mode += 2; //ECS
	else if(_mode_industry == 2) _cv_game_mode += 4; //FIRS
	else if(_mode_industry == 3) _cv_game_mode += 16; //YETI

	seprintf(q, lastof(q), "INSERT INTO `ottd_game` (`id_game`, `id_server`, `id_goal_random`, `seed`, `running`, `landscape`, `map_x`, `map_y`, `companies`, `spectators`, `start_date`, `actual_date`, `ending_date`, `date_create`, `date_modif`, id_goal_type, sub_goal, goal_value, game_length_years, max_coop_players, game_mode) VALUES (NULL, '%i', '%u', '%u', '1', '%i', '%i', '%i', '0', '0', FROM_DAYS('%i'), FROM_DAYS('%i'), NULL, UNIX_TIMESTAMP(), UNIX_TIMESTAMP(), '%i', '%i', '%lld', '%u', '%i', '%u')",
		_settings_client.network.server_id,
		_id_goal_random,
		_settings_game.game_creation.generation_seed,
		_settings_game.game_creation.landscape,
		_settings_game.game_creation.map_x,
		_settings_game.game_creation.map_y,
		_date,
		_date,
		_settings_client.network.goal,
		_settings_client.network.subgoal,
		(int64)_target_goal,
		_settings_client.network.game_length_years,
		_settings_client.network.max_coop_players,
		_cv_game_mode);
	_game_id = DB_Insert(q);
	DB_CleanClientGame();
}

void DB_InsertGameCompanyClient(uint player_id, uint id_company_game)
{
	Query query = conn.query("INSERT INTO `ottd_game_company_client` (`id_client`, `id_company_game`, `point`, `date_update`) VALUES ('");
	query << player_id << "', '" << id_company_game << "', '0', UNIX_TIMESTAMP())";
	DB_Insert(&query);
}
int DB_GetClientLvl(uint16 player_id)
{
	int points = DB_GetClientPoints(player_id);
	Query query = conn.query("SELECT `level` FROM `ottd_ranking` WHERE (`min_point` <= '");
	query << points << "' AND `max_point` >= '" << points << "') ORDER BY `min_point` ASC LIMIT 1";
	return DB_Get<int>(&query);
}
int DB_GetClientMinigoalMinLvl(uint16 player_id)
{
	Query query = conn.query("SELECT min(`level`) FROM `ottd_mini_goal` WHERE `id_mini_goal` NOT IN (SELECT `id_mini_goal` FROM `ottd_client_goal` WHERE id_client='");
	query << player_id << "') AND `id_mini_goal` IN (SELECT DISTINCT `id_mini_goal` FROM `ottd_mini_goal_server` WHERE `id_server` > 0) LIMIT 1";
	return DB_Get<int>(&query);
}
int DB_GetClientPoints(uint16 player_id)
{
	Query query = conn.query("SELECT `point` FROM `ottd_client` WHERE `id_client` = '");
	query << player_id << "' LIMIT 1";
	return DB_Get<int>(&query);
}
void DB_UpdateCompanyGame(Company *c)
{
	if(_settings_client.network.goal == CITYBUILDER && c->index == 0) return; //return if CB server company
	Query query = conn.query("UPDATE `ottd_company_game` SET `date_update` = UNIX_TIMESTAMP(), `performance` = '");
	query << (int)c->old_economy[0].performance_history << "', `value` = '" << CV_CalculateCompanyGoalValue(c, CV) << "', `income` = '" << CV_CalculateCompanyGoalValue(c, INCOME);
	query << "', `money` = '" << c->money << "', `goal_value` = '" << c->goal_value_current << "', `max_client` = '" << (int)c->max_players_at_once;
	query << "' WHERE `id_company_game` = '" << c->idcompany << "' AND `killed` != '1'";
	DB_Update(&query);
}
void DB_UpdateUseClientIp(uint id_ip, int client_id)
{
	Query query = conn.query("UPDATE `ottd_client_ip` SET `date_use` = UNIX_TIMESTAMP() WHERE `id_client` = '");
	query << client_id << "' AND `id_ip` = '" << id_ip << "'";
	DB_Update(&query);
}
bool DB_Connected()
{
	if (!conn.connected() || !conn || !conn.ping()) {
		if (conn.connect(_settings_client.network.db_name, _settings_client.network.db_server, _settings_client.network.db_user, _settings_client.network.db_password, _settings_client.network.db_port)) {
			DEBUG(database, 0, "Server connected to database");
			return true;
		}
		else {
			DEBUG(database, 0, "Server failed to connect to database: err%i, %s", conn.errnum(), conn.error());
			return false;
		}
	}
	return true;
}
uint DB_Insert(const char * ins)
{
	if (DB_Connected()) {
		Query query = conn.query(ins);
		query.execute();
		return (uint)query.insert_id();
	}
	return 0;
}
uint DB_Insert(Query *query)
{
	if (DB_Connected()) {
		query->execute();
		return (uint)query->insert_id();
	}
	return 0;
}

void DB_Update(const char * up)
{
	if (DB_Connected()) {
		Query query = conn.query(up);
		query.execute();
	}
}

void DB_Update(Query *query)
{
	if (DB_Connected()) {
		query->execute();
	}
}

template <class T>
T DB_Get(const char * q, const char * what)
{
	if (DB_Connected()) {
		Query query = conn.query(q);
		if (StoreQueryResult res = query.store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				Row row = *it;
				return (row[what] != mysqlpp::null) ? (T)row[what] : (T)0;
			}
		}
	}
	return (T)0;
}

template <class T>
T DB_Get(Query *query)
{
	if (DB_Connected()) {
		mysqlerror(query);
		if (StoreQueryResult res = query->store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				Row row = *it;
				return (row[0] != mysqlpp::null) ? (T)row[0] : (T)0;
			}
		}
	}
	return (T)0;
}

template <class T>
T DB_Get(Query *query, const char * what)
{
	if (DB_Connected()) {
		if (StoreQueryResult res = query->store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				Row row = *it;
				return (row[what] != mysqlpp::null) ? (T)row[what] : (T)0;
			}
		}
	}
	return (T)0;
}

string DB_Get(Query *query)
{
	if (DB_Connected()) {
		if (StoreQueryResult res = query->store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				Row row = *it;
				return (row[0] != mysqlpp::null) ? (string)row[0] : "";
			}
		}
	}
	return "";
}

Row DB_GetRow(Query *query)
{
	Row row;
	if (DB_Connected()) {
		if (StoreQueryResult res = query->store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				row = *it;
			}
		}
	}
	return row;
}
//message functions
//CLIENT
void CV_ClientMessage(int msg_id, int from_id)
{
	if (from_id <= CLIENT_ID_IRC_MOD) {
		IRC_Message(DB_LoadMessage(msg_id));
	}
	else {
		CV_ClientMessage(DB_LoadMessage(msg_id).c_str(), from_id);
	}
}
void CV_ClientMessage(int msg_id, int from_id, const char * format, ...)
{
	va_list vl;
	va_start(vl, format);
	if (from_id <= CLIENT_ID_IRC_MOD) {
		IRC_Message(DB_LoadMessage(msg_id, format, vl));
	}
	else {
		CV_ClientMessage(DB_LoadMessage(msg_id, format, vl).c_str(), from_id);
	}
	va_end(vl);
}
void CV_ClientMessage(const char * msg, int from_id)
{
	if (from_id <= CLIENT_ID_IRC_MOD) {
		IRC_Message(msg);
	}
	else {
		NetworkServerSendChat(NETWORK_ACTION_CHAT_CLIENT, DESTTYPE_CLIENT, from_id, msg, CLIENT_ID_SERVER);
	}
}
//TEAM
void CV_TeamMessage(int msg_id, byte companyid)
{
	CV_TeamMessage(DB_LoadMessage(msg_id).c_str(), companyid);
}
void CV_TeamMessage(int msg_id, byte companyid, const char * format, ...)
{
	va_list vl;
	va_start(vl, format);
	CV_TeamMessage(DB_LoadMessage(msg_id, format, vl).c_str(), companyid);
	va_end(vl);
}
void CV_TeamMessage(const char * msg, byte companyid)
{
	NetworkServerSendChat(NETWORK_ACTION_CHAT_COMPANY, DESTTYPE_TEAM, (int)companyid, msg, CLIENT_ID_SERVER);
}

//ALL
void CV_BroadcastMessage(int msg_id)
{
	CV_BroadcastMessage(DB_LoadMessage(msg_id).c_str());
}
void CV_BroadcastMessage(int msg_id, const char * format, ...)
{
	va_list vl;
	va_start(vl, format);
	CV_BroadcastMessage(DB_LoadMessage(msg_id, format, vl).c_str());
	va_end(vl);
}
void CV_BroadcastMessage(const char * msg)
{
	NetworkServerSendChat(NETWORK_ACTION_CHAT, DESTTYPE_BROADCAST, INVALID_CLIENT_ID, msg, CLIENT_ID_SERVER);
}
//message
void CV_Message(DestType desttype, int dest, int msg_id)
{
	switch (desttype) {
		case DESTTYPE_CLIENT:
			CV_ClientMessage(msg_id, dest);
			break;
		case DESTTYPE_TEAM:
			CV_TeamMessage(msg_id, dest);
			break;
		default:
		case DESTTYPE_BROADCAST:
			CV_BroadcastMessage(msg_id);
		break;
	}
}
void CV_Message(DestType desttype, int dest, int msg_id, const char * format, ...)
{
	va_list vl;
	va_start(vl, format);
	switch (desttype) {
		case DESTTYPE_CLIENT:
			if (dest <= CLIENT_ID_IRC_MOD) {
				IRC_Message(DB_LoadMessage(msg_id, format, vl));
			}
			else {
				CV_ClientMessage(DB_LoadMessage(msg_id, format, vl).c_str(), dest);
			}
			break;
		case DESTTYPE_TEAM:
			CV_TeamMessage(DB_LoadMessage(msg_id, format, vl).c_str(), dest);
			break;
		case DESTTYPE_BROADCAST:
			CV_BroadcastMessage(DB_LoadMessage(msg_id, format, vl).c_str());
			break;
	}
	va_end(vl);
}
void CV_Message(DestType desttype, int dest, const char * msg)
{
	switch (desttype) {
		case DESTTYPE_CLIENT:
			CV_ClientMessage(msg, dest);
			break;
		case DESTTYPE_TEAM:
			CV_TeamMessage(msg, dest);
			break;
		case DESTTYPE_BROADCAST:
			CV_BroadcastMessage(msg);
			break;
	}
}

std::string DB_LoadMessage(int msg_id)
{
	return DB_FindMessage(msg_id);
}

std::string DB_LoadMessage(int msg_id, const char * format, ...)
{
	string out = "";
	va_list vl;
	va_start(vl, format);
	out = DB_LoadMessage(msg_id, format, vl);
	va_end(vl);
	return out;
}

std::string DB_LoadMessage(string in, const char * format, ...)
{
	string out = "";
	va_list vl;
	va_start(vl, format);
	out = DB_LoadMessage(in, format, vl);
	va_end(vl);
	return out;
}

std::string DB_LoadMessage(int msg_id, const char * format, va_list vl)
{
	return DB_LoadMessage(DB_LoadMessage(msg_id), format, vl);
}
/*
Add type to message
 i  int
 u  uint
 #f  float
 s  char/string
 m  message by id
 g  goal by goal + subgoal + goal table type
 #q  quest by id + quest table type
 c  company by id
 t  town by id
 o  cargo name by cargoid
 U  cargo units name by cargoid
 T  time HOURS:MINUTES:SECONDS
*/
std::string DB_LoadMessage(string in, const char * format, va_list vl)
{
	int i = 0 ;
	string out = "";
	string::size_type loc = in.find("{");
	while(loc != string::npos) {
		out.append(in.substr(0, loc));
		if (format[i] == '\0') break;
		else if (format[i] == 'i') {
			int input = va_arg(vl, int);
			out.append(CV_Input(input));
		}
		else if (format[i] == 'u') {
			uint input = va_arg(vl, uint);
			out.append(CV_Input(input));
		}
		else if (format[i] == 'f') {
			double input = va_arg(vl, double);
			out.append(CV_Input(input));
		}
		else if (format[i] == 's') {
			char * str = va_arg(vl, char*);
			out.append(str);
		}
		else if (format[i] == 'm') {
			out.append(DB_LoadMessage(va_arg(vl, int)));
		}
		else if (format[i] == 'g') {
			int goal = va_arg(vl, int);
			int subgoal = va_arg(vl, int);
			int type = va_arg(vl, int);
			out.append(DB_LoadGoalMessage(goal, subgoal, type));
		}
		else if (format[i] == 'q') {
			int goal = va_arg(vl, int);
			int type = va_arg(vl, int);
			out.append(DB_FindMiniGoal(goal, (OttdMinigoalMessage)type));
		}
		else if (format[i] == 'c') {
			int input = va_arg(vl, uint);
			char company_name[NETWORK_COMPANY_NAME_LENGTH] = "bugus";
			Company *c = Company::GetIfValid(input);
			if (c != NULL) {
				SetDParam(0, input);
				GetString(company_name, STR_COMPANY_NAME, lastof(company_name));
			}
			out.append(company_name);
		}
		else if (format[i] == 't') {
			int input = va_arg(vl, uint);
			char townname [64] = "ttt";
			Town *t = Town::GetIfValid(input);
			if (t != NULL) {
				SetDParam(0, input);
				GetString(townname, STR_TOWN_NAME, lastof(townname));
			}
			out.append(townname);
		}
		else if (format[i] == 'o') {
			int input = va_arg(vl, int);
			char name[128] = "invalid";
			if (input >= 0 && input < NUM_CARGO) {
				CargoSpec *cs = CargoSpec::Get(input);
				if (cs->IsValid()) {
					GetString(name, cs->name, lastof(name));
				}
			}
			out.append(name);
		}
		else if (format[i] == 'T') {
			char ctime[32];
			uint sec = va_arg(vl, uint);
			uint min = sec / 60;
			sec = sec % 60;
			uint hour = min / 60;
			min = min % 60;
			seprintf(ctime, lastof(ctime) , "%02i:%02i:%02i", hour, min, sec);
			out.append(ctime);
		}
		else if (format[i] == 'U') {
			int input = va_arg(vl, int);
			char units[512] = "invalid";
			if (input >= 0 && input < NUM_CARGO) {
				CargoSpec *cs = CargoSpec::Get(input);
				if (cs->IsValid()) {
					SetDParam(0, 13);
					GetString(units, cs->quantifier, lastof(units));
					for (int j = 0; j != sizeof(units); j++) {
						if (!((units[j] >= '0' && units[j] <= '9') || units[j] == ',' || units[j] == '-')) {
							strecpy(units, units + j, lastof(units));
							break;
						}
					}
				}
			}
			out.append(units);
		}

		i++;

		string::size_type loc2 = in.find("}");
		if (loc2 != string::npos) {
			in = in.substr(loc2 + 1);
		}
		else {
			in = in.substr(loc + 5);
		}
		loc = in.find("{");
	}
	out.append(in);
	return out;
}

template <class T>
T DB_FindMiniGoal(int id_minigoal, OttdMinigoalMessage type){
	DbMsgMGiter DbMGelement = _dbmessageminigoal.find(id_minigoal);
	if (DbMGelement != _dbmessageminigoal.end())
	{
		return (DbMGelement->second)->FindMiniGoal<T>(type);
	}
	return (T)0;
}

std::string DB_FindMiniGoal(int id_minigoal, OttdMinigoalMessage type){
	DbMsgMGiter DbMGelement = _dbmessageminigoal.find(id_minigoal);
	if (DbMGelement != _dbmessageminigoal.end())
	{
		return (DbMGelement->second)->FindMiniGoalMessage(type);
	}
	return "";
}

std::string DB_FindGoalType(int id_goaltype, OttdGoalMessage type)
{
	DbMsgGTiter DbGMelement = _dbmessagegoaltype.find(id_goaltype);
	if (DbGMelement != _dbmessagegoaltype.end()) {
		return (DbGMelement->second)->FindGoalTypeMessage(type);
	}
	return "";
}

std::string DB_FindMessage(int id)
{
	DbMsgElt DbMessageElement = _dbmessage.find(id);
	if (DbMessageElement != _dbmessage.end()) {
		return (DbMessageElement->second)->DbGetMessage();
	}
	return "not found";
}

std::string DB_LoadGoalMessage(int goal_id, int subgoal, int msg)
{
	std::string text = DB_FindGoalType(goal_id, (OttdGoalMessage)msg);
	if (goal_id == CARGOQ || goal_id == CARGOI || goal_id == CARGOT || goal_id == CARGOINCOME) {
		if (msg == GM_UNITS) {
			return DB_LoadMessage(text, "U", subgoal);
		}
		else {
			return DB_LoadMessage(text, "o", subgoal);
		}
	}
	else if (goal_id == TRAININCOMERCFACTOR || goal_id == TRAINSWITHINCOME || goal_id == BUSESWITHINCOME
		|| goal_id == INDUSTRY || goal_id == TOURISTCENTRE || goal_id == STATIONCARGO)
	{
		return DB_LoadMessage(text, "i", subgoal);
	}
	return text;
}

void DB_SpecMinutes(NetworkClientInfo *ci, int seconds)
{
	const char * ip = CV_GetClientIP(ci->client_id);
	std::string country_code = DB_GetClientCountryCode(ip);

	Query query = conn.query("INSERT INTO `ottd_ip` (`id_ip`, `exclude`, `ip`, `date_create`, `country`, `spectator_till`) VALUES (NULL, '0', ");
	query << quote << ip << ", UNIX_TIMESTAMP(), " << quote << country_code << ", UNIX_TIMESTAMP() + " << seconds << ")";
	query << " ON DUPLICATE KEY UPDATE `spectator_till` = UNIX_TIMESTAMP() + '" << seconds << "'";
	DB_Update(&query);
}
bool DB_IsSpectator(NetworkAddress address)
{
	if (!DB_Connected()) return false;
	Query query = conn.query("SELECT `id_ip` FROM `ottd_ip` WHERE `ip` = ");
	query << quote << address.GetHostname() << " AND `spectator_till` > UNIX_TIMESTAMP()";
	return (DB_Get<uint>(&query) != 0);
}
uint DB_SpectatorSeconds(const char * ip)
{
	if (!DB_Connected()) return false;
	Query query = conn.query("SELECT `spectator_till` - UNIX_TIMESTAMP() FROM `ottd_ip` WHERE `ip` = ");
	query << quote << ip << " AND `spectator_till` > UNIX_TIMESTAMP()";
	return DB_Get<uint>(&query);
}
void DB_BanIP(const char * ip, int days, const char * by, const char * why)
{
	if(!DB_Connected()) return;
	DB_InsertIP(ip);
	days = min(days, 8192);
	Query query = conn.query("UPDATE `ottd_ip` SET `exclude` = 0, `banned_till` = UNIX_TIMESTAMP() + '");
	query << (days * 86400) << "', `banned_by` = " << quote << by << ", `banned_why` =" << quote << why << ", `banned_when` = UNIX_TIMESTAMP() WHERE `ip` = " << quote << ip;
	DB_Update(&query);
}
/*void DB_unban(const char * ip)
{//todo return
	Query query = conn.query("UPDATE `ottd_ip` SET `banned_till` = NULL WHERE `ip` = ");
	query << quote << ip;
	DB_Update(&query);
}*/

bool DB_IsBanned(NetworkAddress address)
{
	if (DB_Connected()) {
		Query query = conn.query("SELECT `ip` FROM `ottd_ip` WHERE `banned_till` > UNIX_TIMESTAMP() AND `exclude` != '1'");
		if (StoreQueryResult res = query.store()) {
			StoreQueryResult::const_iterator it;
			for (it = res.begin(); it != res.end(); ++it) {
				Row row = *it;
				char ip[64];
				strecpy(ip, ((std::string)row["ip"]).c_str(), lastof(ip));
				if (address.IsInNetmask(ip)) return true;
			}
		}
	}
	return false;
}

uint16 DB_GetWebID(uint16 player_id)
{
	if (!DB_Connected()) return 0;
	Query query = conn.query("SELECT `id_web_user` FROM `ottd_client` WHERE `id_client` = '");
	query << (uint)player_id << "' LIMIT 1";
	return DB_Get<uint16>(&query);
}
uint8 DB_GetWebRid(uint16 uid)
{//get user role ADMIN=7, MOD=5
	if (!DB_Connected()) return 0;
	//conn.select_db(_settings_client.network.db_name2);
	Query query = conn.query("SELECT MAX(`rid`) FROM `web_users_roles` WHERE `uid` = '");
	query << uid << "' LIMIT 1";
	uint8 temp = DB_Get<uint8>(&query);
	//conn.select_db(_settings_client.network.db_name);
	return temp;
}

uint DB_IsBest(Company *c)//returns position
{
	if (!DB_Connected()) return 0;
	bool timebase = _settings_client.network.goal_value == 0 || _settings_client.network.use_timetable;
	Money value = timebase ? c->goal_value_current : (Money)_settings_client.network.goal_value;

	Query query = conn.query("SELECT (COUNT(`ottd_company_game`.`goal_value`)+1) AS gvalue FROM `ottd_game` INNER JOIN `ottd_company_game` ON `ottd_company_game`.`id_game` = `ottd_game`.`id_game` WHERE `ottd_game`.`id_goal_random` = '");
	query << (int)_id_goal_random << "' AND `ending_date` IS NOT NULL AND `ottd_game`.`goal_value` IS NOT NULL AND `ottd_company_game`.`goal_value` >= '" << value << "'";
	if(!timebase){
		query << " AND (`ottd_company_game`.`date_update` - `ottd_company_game`.`date_create`) <= '" << ((uint)time(0) - c->realtime_start) << "'";
	}
	return DB_Get<uint>(&query);
}

void DB_BestList(int from_id) {
	if (!DB_Connected()) return;
	Query query = conn.query();
	//time based game, returns goal value
	if(_settings_client.network.goal_value == 0 || _settings_client.network.use_timetable){
		query << "SELECT `ottd_company`.`name` AS `name`, `ottd_company_game`.`goal_value` AS `value`, `ottd_company_game`.`id_company_game` AS idcg FROM `ottd_game` INNER JOIN `ottd_company_game` ON `ottd_game`.`id_game` = `ottd_company_game`.`id_game` INNER JOIN `ottd_company` ON `ottd_company`.`id_company` = `ottd_company_game`.`id_company` WHERE `ottd_game`.`id_goal_random` = '";
		query << (int)_id_goal_random << "' AND `running` = '0' AND `ottd_game`.`ending_date` IS NOT NULL AND `ottd_company_game`.`goal_value` > '0' AND `ottd_company_game`.`killed` != '1' ORDER BY `ottd_company_game`.`goal_value` DESC LIMIT 0, 5";
	}
	//goal based game, returns time
	else {
		query << "SELECT `ottd_company`.`name` AS `name`, `ottd_company_game`.`goal_value` AS `value`, `ottd_company_game`.`id_company_game` AS idcg, SEC_TO_TIME(`ottd_company_game`.`date_update` - `ottd_company_game`.`date_create`) AS `playedtime` FROM `ottd_game`";
		query << " INNER JOIN `ottd_company_game` ON `ottd_game`.`id_game` = `ottd_company_game`.`id_game` AND `ottd_company_game`.`goal_value` > `ottd_game`.`goal_value` INNER JOIN `ottd_company` ON `ottd_company`.`id_company` = `ottd_company_game`.`id_company` WHERE `ottd_game`.`id_goal_random` = '";
		query << (int)_id_goal_random << "' AND `ending_date` IS NOT NULL AND `ottd_company_game`.`goal_value` > 0 AND `ottd_company_game`.`killed` != 1 ORDER BY `playedtime` ASC LIMIT 5";
	}

	if (StoreQueryResult res = query.store()) {
		uint pos = 1;
		StoreQueryResult::const_iterator it;
		for (it = res.begin(); it != res.end(); ++it) {
			Row row = *it;
			if (pos == 1) CV_ClientMessage(MSG_BEST_GAMES, from_id); //Best games:

			string players = "";
			bool first = true;
			Query query2 = conn.query("SELECT `name` FROM `ottd_game_company_client` INNER JOIN `ottd_client` ON `ottd_game_company_client`.`id_client` = `ottd_client`.`id_client` WHERE `id_company_game` = '");
			query2 << (int)row["idcg"] << "' LIMIT 0, 15";
			if (StoreQueryResult res2 = query2.store()){
				players = ":";
				StoreQueryResult::const_iterator it2;
				for (it2 = res2.begin(); it2 != res2.end(); ++it2) {
					Row row2 = *it2;
					if(!first) players.append(", ");
					first = false;
					if (row2["name"] != mysqlpp::null) {
						players.append((std::string)row2["name"]);
					}
				}
			}

			if(_settings_client.network.goal_value == 0 || _settings_client.network.use_timetable){
				char val[64];
				CV_ParseValue((double)row["value"], val);
				CV_ClientMessage(MSG_SCORE, from_id, "ussgs", pos, row["name"].c_str(), val, _settings_client.network.goal, _settings_client.network.subgoal, GM_UNITS, players.c_str());
			}
			else{
				CV_ClientMessage(MSG_SCORE, from_id, "ussss", pos, row["name"].c_str(), row["playedtime"].c_str(), players.c_str(), "");
			}
			pos++;
		}
	}
}

Money DB_GetAvgScore(int id_goal_random)
{
	Money average = 0;
	Money count = 0;
	if (!DB_Connected()) return 0;
	Query query = conn.query("SELECT ROUND(AVG(`gvalue`)) AS `average`, COUNT(`gvalue`) AS `count` FROM (SELECT MAX(`ottd_company_game`.`goal_value`) AS `gvalue` FROM `ottd_game` INNER JOIN `ottd_company_game` ON `ottd_company_game`.`id_game` = `ottd_game`.`id_game`");
	query << " WHERE `ottd_game`.`id_goal_random` = '" << id_goal_random;
	query << "' AND `ottd_company_game`.`goal_value` > 0 AND `ottd_company_game`.`goal_value` IS NOT NULL GROUP BY `ottd_game`.`id_game` ORDER BY `ottd_game`.`id_game` DESC LIMIT 0, 100) AS `alias`";
	if (StoreQueryResult res = query.store()) {
		StoreQueryResult::const_iterator it;
		for (it = res.begin(); it != res.end(); ++it) {
			Row row = *it;
			average = row["average"] != mysqlpp::null ? (Money)row["average"] : (Money)0;
			count   = row["count"]   != mysqlpp::null ? (Money)row["count"]   : (Money)0;
		}
	}
	//if less than 5 games, return 0 -> when scoring we use best company score as _target
	return (count < 5) ? (Money)0 : average;
}

string md5_sum(const char * str){
	if((int)strlen(str) == 32) return string(str, 32); //return if it is already md5 (32 chars password will fail!
	char buf[64];
	uint8 digest[16];
	Md5 checksum;
	checksum.Append(str, strlen(str));
	checksum.Finish(digest);
	md5sumToString(buf, lastof(buf), digest);
	strtolower(buf);
	return (string)buf;
}
//save client - saveme/scoring
void DB_AddUpdateClientGame(NetworkClientInfo *ci, CompanyID to_company_id){
	if (_game_end == -1) {
		/*Query query = conn.query("INSERT INTO `ottd_client_game` (`id_client`, `id_server`, `id_game`, `company_id`) VALUES ('");
		query << ci->player_id << "', '" << _settings_client.network.server_id << "', '" << _game_id << "', '" << to_company_id << "')";
		DB_Insert(&query);

		Query query2 = conn.query("UPDATE `ottd_client_game` SET `company_id` = '");
		query2 << to_company_id << "' WHERE `id_client`= '" << ci->player_id << "' AND `id_server` = '" << _settings_client.network.server_id << "' AND `id_game` = '" << _game_id << "'";
		DB_Update(&query2);*/
		Query query = conn.query("INSERT INTO `ottd_client_game` (`id_client`, `id_server`, `id_game`, `company_id`) VALUES ('");
		query << ci->player_id << "', '" << _settings_client.network.server_id << "', '" << _game_id << "', '" << to_company_id << "')";
		query << " ON DUPLICATE KEY UPDATE `company_id` = '" << to_company_id << "'";
		query.execute();
	}
}

void DB_DeleteClientGame(uint32 c_index){
	Query query = conn.query("DELETE FROM `ottd_client_game` WHERE `id_server` = '");
	query << _settings_client.network.server_id << "' AND `id_game` = '" << _game_id << "' AND `company_id` = '" << c_index << "'";
	DB_Update(&query);
}

void DB_CleanClientGame(){
	Query query = conn.query("DELETE FROM `ottd_client_game` WHERE `id_server` = '");
	query << _settings_client.network.server_id << "' AND `id_game` != '" << _game_id << "'";
	DB_Update(&query);
}

uint8 DB_GetRole(uint16 player_id){
	if (!DB_Connected() || player_id == 0) return 0; //player=0
	return DB_GetWebRid(DB_GetWebID(player_id)); //admin=7,mod=5,client=0
}
//client is mod or higher
bool DB_IsModerator(int from_id)
{
	if(_adminonly) return false;
	if (from_id <= CLIENT_ID_IRC_MOD) return true;
	NetworkClientInfo *ci = NetworkClientInfo::GetByClientID((ClientID)from_id);
	if (ci != NULL && ci->player_role >= RID_MOD) return true;
	return false;
}
//client is admin or higher
bool DB_IsAdmin(int from_id)
{
	if (from_id == CLIENT_ID_IRC_ADMIN) return true;
	NetworkClientInfo *ci = NetworkClientInfo::GetByClientID((ClientID)from_id);
	if (ci != NULL && ci->player_role >= RID_ADMIN) return true;
	return false;
}
int DB_SelectGameRuns(){
	Query query = conn.query("SELECT `gameruns` FROM `ottd_server` WHERE `id_server` = '");
	query << _settings_client.network.server_id << "' LIMIT 1";
	return DB_Get<int>(&query);
}
void DB_UpdateGameRuns(int gameruns){
	Query query = conn.query("UPDATE `ottd_server` SET `gameruns` = '");
	query << gameruns << "' WHERE `id_server` = '" << _settings_client.network.server_id << "' LIMIT 1";
	DB_Update(&query);
}
/* LOG FUNCTIONS*/
void DB_LogGameInfo()
{
	uint city = 0;
	uint towns = 0;
	uint town = 0;
	uint bigtown = 0;
	Town *t;
	FOR_ALL_TOWNS(t) {
		if(t->larger_town) city++;
		else if(t->cache.population > _settings_client.network.cb_town_pop_claim) bigtown++;
		else town++;
		towns++;
	}

	uint ind = 0;
	int indcount[NUM_INDUSTRYTYPES];
	for(uint j = 0; j < NUM_INDUSTRYTYPES; j++){ indcount[j] = 0; }

	const Industry *i;
	FOR_ALL_INDUSTRIES(i) {
		indcount[i->type]++;
		ind++;
	}

	DB_Log(DBLGAME, NULL, towns, town, bigtown, city);
	DB_Log(DBLGAME, NULL, 0, ind, 0, 0, "INDALL");

	for(uint j = 0; j < NUM_INDUSTRYTYPES; j++){
		if(indcount[j] > 0){
			const IndustrySpec *indspec = GetIndustrySpec(j);
			char industryname[64];
			GetString(industryname, indspec->name, lastof(industryname));
			DB_Log(DBLGAME, NULL, 0, j, indcount[j], 0, industryname);
		}
	}
}

/*
	time            UNIX_TIMESTAMP()
	id_game     %u  _game_id
	date        %i  _date
	date_fract  u%  _date_fract
	company          1xx
	tile        %u  client_id, action
	p1          %u  client_playas, desttype
	p2          %u  rev, player_id, dest
	cmd         %i  fromid
	text        %s  chat, command, name
	ip          %s  ip, name
*/

void DB_Log(DBLogType type, NetworkClientInfo *ci, int par1, int par2, int par3, int par4, const char * msg){
	if (!DB_Connected()) return;
	Query query = conn.query("INSERT INTO `ottd_log` (`time`, `company`, `id_game`, `date`, `date_fract`, `tile`, `p1`, `p2`, `cmd`, `name`, `text`, `ip`) VALUES (UNIX_TIMESTAMP(), ");
	query << (int)type << ", " << _game_id << ", " << (int)_date << ", " << (uint)_date_fract << ", ";
	switch(type){
		case DBLJOIN:
			query << (uint)ci->client_id << ", " //tile
				<< (uint)ci->client_playas  //p1
				<< ", '0', '0', SUBSTR(" << quote << ci->client_name << ", 1, 32), '" //p2, cmd, name
				<< DB_GetClientCountryCode(CV_GetClientIP(ci->client_id)) << "', " //text
				<< quote << CV_GetClientIP(ci->client_id) << ")"; //ip
			break;
		case DBLQUIT:
			if(ci == NULL) return;
			query << (uint)ci->client_id << ", '0', '0', '0', "
				<< quote << ci->client_name << ", '', " //name, text
				<< quote << CV_GetClientIP(ci->client_id) << ")"; //ip
			break;
		case DBLUPD:
			query << (uint)ci->client_id << ", " //tile
				<< (uint)ci->client_playas << ", " //p1
				<< (uint)ci->player_id << ", '0', SUBSTR(" //p2, cmd
				<< quote << ci->client_name << ", 1, 32), '', " //name, text
				<< quote << CV_GetClientIP(ci->client_id) << ")"; //ip
			break;
		case DBLCHAT:
			query << par1 << ", " //tile
				<< par2 << ", " //p1
				<< par3 << ", " //p2
				<< (uint)ci->client_id << ", " //cmd
				<< quote << ci->client_name << ", " //name
				<< quote << msg << ", " //text
				<< quote << CV_GetClientIP(ci->client_id) << ")" ; //ip
			break;
		case DBLCOMM:
			query << (uint)ci->client_id << ", " //tile
				<< ci->client_playas << ", " //p1
				<< ci->player_id << ", '0', " //p2, cmd
				<< quote << ci->client_name << ", " //name
				<< quote << msg << ", " //text
				<< quote << CV_GetClientIP(ci->client_id) << ")"; //ip
			break;
		case DBLCHECK:
			query << (uint)ci->client_id << ", " //tile
				<< (uint)ci->client_playas << ", " //p1
				<< par1 << ", '0', " //p2, cmd
				<< quote << ci->client_name << ", '', " //name, text
				<< quote << CV_GetClientIP(ci->client_id) << ")" ; //ip
			break;
		case DBLCIERR:
			query << (uint)ci->client_id << ", " //tile
				<< (uint)ci->client_playas //p1
				<< ", '0', '0', " //p2, cmd
				<< quote << ci->client_name << ", " //name
				<< quote << msg << ", " //text
				<< quote << CV_GetClientIP(ci->client_id) << ")"; //ip
			break;
		case DBLGAME:
		case DBLCOMMI:
			query << par1 << ", " //tile
				<< par2 << ", " //p1
				<< par3 << ", " //p2
				<< par4 << ", '', " //cmd, name
				<< quote << msg << ", '')"; //text, ip
			break;
		default: return;
	}
	query.execute();
}

void DB_LogMod(const char * action, NetworkClientInfo *ci, int mod_id, const char * modname, const char * note, int par1){
	if (!DB_Connected()) return;
	int player_id = ci == NULL ? 0 : ci->player_id;
	std::string name = ci == NULL ? "" : string(ci->client_name);
	int company = ci == NULL ? par1 : ci->client_playas;
	std::string ip = ci == NULL ? "" : string(CV_GetClientIP(ci->client_id));

	Query query = conn.query("INSERT INTO `ottd_history_mod` (`time`, `game_id`, `action`, `player_client_id`, `client_name`, `id_company_game`, `player_company`, `id_ip`, `mod_client_id`, `mod_name`, `note`) VALUES (UNIX_TIMESTAMP(), ");
	query << _game_id << ", '" << action << "', " << player_id << ", "  << quote << name << ", '', " << company << ", '" << ip << "', "  << mod_id << ", " << quote << modname << ", "  << quote << note << ")";
	query.execute();
}

/*
void mysql_escape_string(char * to, const char * from, uint length) {
	const char * end;
	for (end = from + length; from != end ; from++) {
		switch (*from) {
			// Must be escaped for 'mysql'
			case 0   : *to++= '\\'; *to++= '0'; break;
			case '\n': *to++= '\\'; *to++= 'n'; break;
			case '\r': *to++= '\\'; *to++= 'r'; break;
			case '\"': *to++= '\\'; *to++= '\"'; break;
			case '\'': *to++= '\\'; *to++= '\''; break;
			case '%' : *to++= '\\'; *to++= '%'; break;
			case '_' : *to++= '\\'; *to++= '_'; break;
			default  : *to++= *from; break;
		}
	}
	*to = 0;
}*/
/* ///LOG FUNCTIONS*/

void mysqlerror(Query *query){
	if(!query->errnum()) return;
	fprintf(stdout, "%sdbg: [query] %s\n", GetLogPrefix(), query->str().c_str());
	fflush(stdout);
	DEBUG(database, 0, "Query Error %i - %s", query->errnum(), query->error());
}

void mysqldebug(Query *query){
	fprintf(stdout, "%sdbg: [query] %s\n", GetLogPrefix(), query->str().c_str());
	fflush(stdout);
	DEBUG(database, 0, "Query Error %i - %s", query->errnum(), query->error());
}

