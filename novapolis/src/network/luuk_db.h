#ifndef LUUK_DB_H
#define LUUK_DB_H

/*
http://tangentsoft.net/mysql++/
http://tangentsoft.net/mysql++/doc/
*/

#include "luuk.h"
#include "../stdafx.h"
#include "network_type.h"	//DestType + NetworkAction
#include "network_base.h"	//NetworkClientInfo  +  "core/address.h"
#include "../company_type.h"	//Company + CompanyID + CompanyByte
#include "../economy_type.h"	//Money
#include "../tile_type.h"	//TileIndex
#include <iomanip>
#include <string>
#include <list>
#include <map>

extern uint8 _cv_game_mode;

struct CV_Goal {
	int goal_type;
	int sub_goal;
};

enum LogSaveReplay{ ///< enable game log  37 53 165
	LSRJOIN = 0, ///<   1 100 log client join
	LSRQUIT,     ///<   2 101 log client quit
	LSRCLIENT,   ///<   4 102 log client change clientinfo
	LSRCOMMANDS, ///<   8     log client actions
	LSRCHAT,     ///<  16 103 log chat
	LSRMAP,      ///<  32     save map at start and end game
	LSRGAMEINFO, ///<  64 105 log industry and town count at the game start
	LSRCHATCMD,  ///< 128 104 log chat commands
	LSRCBSTAT,   ///< 256     log cb statistics - DISCARDED
	LSRCOMMINT,  ///< 512 109 log internal DoCommands
	//106 - revcheck, 107 - moderating actions, 108 - disconnection errors(desync)
};

enum DBLogType {
	DBLJOIN  = 100,
	DBLQUIT  = 101,
	DBLUPD   = 102,
	DBLCHAT  = 103,
	DBLCOMM  = 104,
	DBLGAME  = 105,
	DBLCHECK = 106,
	DBLMOD   = 107,
	DBLCIERR = 108,
	DBLCOMMI = 109,
};

enum UserRoles {
	RID_PLAYER = 0,
	RID_CLIENT = 1,
	RID_PREMIUM = 3,
	RID_MOD = 5,
	RID_ADMIN = 7,
};

enum OttdAltMessage {
	OTTD_HELP,
	OTTD_MOD_HELP,
	OTTD_CB_HINT,
	OTTD_RULES,
	OTTD_AD,
};

enum OttdMinigoalMessage {
	MG_GOAL_TYPE,
	MG_SUBGOAL,
	MG_NAME, //1 old id
	MG_VALUE,
	MG_POINT,
	MG_LEVEL,
	MG_QUEST, //2
	MG_STORY, //3
};

enum OttdGoalMessage {
	GM_GOAL_TYPE,
	GM_LINE,    //1 old id, text_1line
	GM_UNITS,   //2 text_units
	GM_DEF,     //  def_value
	GM_NAME,    //6 name
	GM_GOAL,    //3 text_goal
	GM_COMMAND, //4 text_command
	GM_GOAL2,   //5 text_goal2
};

class cDbMessage
{
	public:
		cDbMessage(int p_iMesgId, const char * p_sEn);
		std::string DbGetMessage();
	protected:
		int	iMesgId;
		std::string	sEn;
	private:
};

class cMessageList
{
	public:
		cMessageList(int p_iMesgId, int p_iServerId, int p_iOrder, int p_iMonth);
		int MessageId(int id_server, bool from_client);
	protected:
		int	iMessageId;
		int	iServerId;
		int iOrder;
		int iMonth;
	private:
};

class cDbMessageMiniGoal
{
	public:
		cDbMessageMiniGoal(int p_iMiniGoalId, uint8 p_bGoalType, int p_iSubgoal, const char * p_sName, Money p_mValue, int8 p_iPoint, uint8 p_bLevel, const char * p_sQuest, const char * p_sStory);
		template <class T>T FindMiniGoal(OttdMinigoalMessage type);
		std::string FindMiniGoalMessage(OttdMinigoalMessage type);
	protected:
		int iMiniGoalId;
		uint8 bGoalType;
		int iSubgoal;
		std::string sName;
		Money mValue;
		int8 iPoint;
		uint8 bLevel;
		std::string sQuest;
		std::string sStory;
	private:
};

class cDbMessageGoalType
{
	public:
		cDbMessageGoalType(int p_iGoalType, const char * p_sName, int p_iValue, const char * p_sLine, const char * p_sUnits, const char * p_sGoal, const char * p_sCommand, const char * p_sGoal2);
		int FindGoalType(OttdGoalMessage type);
		std::string FindGoalTypeMessage(OttdGoalMessage type);
	protected:
		int iGoalType;
		std::string sName;
		int iValue;
		std::string sLine;
		std::string sUnits;
		std::string sGoal;
		std::string sCommand;
		std::string sGoal2;
	private:
};

typedef std::list<cMessageList *> MessageList;
typedef std::list<cMessageList *>::iterator MessageListIterator;

typedef std::map<int, cDbMessage *> DbMessage;
typedef std::map<int, cDbMessage *>::iterator DbMsgElt;

typedef std::map<int, cDbMessageMiniGoal *> DbMessageMiniGoal;
typedef std::map<int, cDbMessageMiniGoal *>::iterator DbMsgMGiter;

typedef std::map<int, cDbMessageGoalType *> DbMessageGoalType;
typedef std::map<int, cDbMessageGoalType *>::iterator DbMsgGTiter;

bool DB_Connected();

void CV_ClientMessage(int msg_id, int from_id);
void CV_ClientMessage(int msg_id, int from_id, const char * format, ...);
void CV_ClientMessage(const char * msg, int from_id);

void CV_TeamMessage(int msg_id, byte companyid);
void CV_TeamMessage(int msg_id, byte companyid, const char * format, ...);
void CV_TeamMessage(const char * msg, byte companyid);

void CV_BroadcastMessage(int msg_id);
void CV_BroadcastMessage(int msg_id, const char * format, ...);
void CV_BroadcastMessage(const char * msg);

void CV_Message(DestType desttype, int dest, int msg_id);
void CV_Message(DestType desttype, int dest, int msg_id, const char * format, ...);
void CV_Message(DestType desttype, int dest, const char * msg);

void DB_LoadAllMessage(); //luuk.cpp

std::string DB_LoadMessage(int msg_id);
std::string DB_LoadMessage(int msg_id, const char * format, va_list vl);
std::string DB_LoadMessage(int msg_id, const char * format, ...);
std::string DB_LoadMessage(std::string in, const char * format, va_list vl);
std::string DB_LoadMessage(std::string in, const char * format, ...);

std::string DB_LoadGoalMessage(int goal_id, int subgoal, int msg);

void DB_LoadMsgs(int from_id, OttdAltMessage table);
std::string DB_FindMessage(int id);

CV_Goal DB_IsGoalCommand(char * msg); //luuk.cpp
CV_Goal DB_IsSubGoalCommand(char * msg); //luuk.cpp
void DB_PrintGoalCommands(int from_id); //luuk.cpp
void CV_Me(int from_id); //luuk.cpp
void CV_Rank(int dest, int count, int from_position, bool ordertype = true); //luuk.cpp
void DB_Register(char * name, char * pass); //luuk.cpp

bool DB_DeleteMinigoalResult(uint player_id, uint id_minigoal); //luuk.cpp
void DB_MinigoalsList(NetworkClientInfo *ci, int cid); //luuk.cpp
void DB_CheckMinigoals(NetworkClientInfo *ci, Company *c);	//luuk.cpp

void DB_BanIP(const char * ip, int days, const char * by, const char * why); //network_server.cpp
//void DB_unban(const char *ip);
bool DB_IsBanned(NetworkAddress address);//tcp_listen.h

void DB_InsertGame(); //luuk.cpp
void DB_UpdateGameRunning(bool running); //luuk.cpp
void DB_UpdateGameLaunch(); //luuk.cpp

uint DB_GetCompanyID(char * company_name); //luuk.cpp
uint DB_AddCompany(char * company_name); //luuk.cpp

uint DB_AddCompanyGame(uint company_id, Company *c); //luuk.cpp
void DB_UpdateCompanyGameID(uint company_id, Company *c); //luuk.cpp
void DB_UpdateCompanyGameKilled(uint company_id, bool killed); //luuk.cpp
void DB_UpdateCompanyGame(Company *c); //luuk.cpp

void DB_InsertGameCompanyClient(uint player_id, uint id_company_game); //luuk.cpp

void DB_AddUpdateClientGame(NetworkClientInfo *ci, CompanyID to_company_id); //luuk.cpp, luuk_goal.cpp
void DB_DeleteClientGame(uint32 c_index); //luuk.cpp

int DB_GetPlayerID(NetworkClientInfo *ci, char newname[NETWORK_CLIENT_NAME_LENGTH]); //luuk.cpp
std::string DB_GetClientCountry(const char * IP); //luuk.cpp
int DB_CompClientPass(int from_id, char * name, char * pass); //luuk.cpp

void DB_SpecMinutes(NetworkClientInfo *ci, int seconds); //luuk.cpp
bool DB_IsSpectator(NetworkAddress address); //luuk.cpp, network_server.cpp
uint DB_SpectatorSeconds(const char * ip); //luuk.cpp
uint8 DB_GetRole(uint16 player_id); //luuk.cpp
bool DB_IsModerator(int from_id); //luuk.cpp
bool DB_IsAdmin(int from_id); //luuk.cpp

int DB_GetIPID(NetworkClientInfo * ci); //luuk.cpp
int DB_InsertIP(NetworkClientInfo * ci); //luuk.cpp
uint DB_InsertIPtoClient(int id_NID, int id_client); //luuk.cpp
const char * CV_GetClientIP(int from_id); //luuk.cpp

/* points*/
std::string DB_SaveClientGameClients(uint id_cg, CompanyByte c_index, Points points); //luuk_goal.cpp
void DB_GetClientsIds(CompanyID companyid, Points *points); //luuk_goal.cpp
Money DB_GetClientsAvgScore(uint player_id); //luuk.cpp
uint DB_GetGameAvgTime(); //luuk.cpp
void DB_UpdateCompanyGameAddPoints(uint id_company_game, int points); //luuk_goal.cpp

void DB_Next_goal(); //luuk.cpp
void DB_LoadNewGame(); //luuk.cpp
void DB_LoadGameStarts(int from_id); //luuk.cpp
void DB_LoadCBreq(); //luuk.cpp

uint DB_IsBest(Company *c); //luuk.cpp
void DB_BestList(int from_id); //luuk.cpp

void DB_UpdateGameRuns(int gameruns); //luuk.cpp
int DB_SelectGameRuns(); //luuk.cpp
/* LOG */
void DB_ClearOldLogs(); //luuk.cpp
void DB_LogGameInfo();
void DB_Log(DBLogType type, NetworkClientInfo *ci = NULL, int par1 = 0, int par2 = 0, int par3 = 0, int par4 = 0, const char * msg = "");
void DB_LogMod(const char * action, NetworkClientInfo *ci, int mod_id, const char * modname, const char * note = "", int par1 = -1);
#endif
