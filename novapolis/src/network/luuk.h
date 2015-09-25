#ifndef LUUK_H
#define LUUK_H

#include "../stdafx.h"
#include <iomanip>	//string
#include "../company_type.h"	//CompanyByte + Company + CompanyID
#include "../economy_type.h"	//Money
#include "network_type.h"	//NetworkClientInfo + ClientID
#include "network_internal.h"	//CommandPacket
#include "../industrytype.h"	//IndustrySpec
#include "../industry.h"	//Industry

enum RestartTypes{
	NOTHING, //restart types
	RESTART,
	QUIT,
	PAUSE,
	LOAD,
};

enum IRCRoles {
	IRC_NONE = 0,
	IRC_SERVER = -1,
	IRC_CLIENT = -2,
	IRC_VOICE = -3,
	IRC_HALFOP = -4,
	IRC_OP = -5,
	IRC_MOD = IRC_VOICE,
	IRC_ADMIN = IRC_OP,
	CLIENT_ID_IRC_ADMIN = IRC_OP,
	CLIENT_ID_IRC_MOD = IRC_VOICE,
};

enum LoginStatus {
	VALID_CLIENT = -2,             //client exists
	VALID_USER = -1,               //user exists, but not client
	INVALID_USER = 0,              //user not in user/web DB
	INVALID_CLIENT = INVALID_USER, //client not in client DB
};

struct Points {
	int point; //absolute points ... per company
	int credits; //credits for various actions
	int players; //players count in one company
	uint playerid[10]; //player id
	int ppoint[10]; // relative points ...per player

	Points(): point(0), credits(0), players(0), playerid(), ppoint() {}
};

extern int _game_end; //luuk_db.cpp, luuk_goal.cpp
extern char _winner_name[NETWORK_COMPANY_NAME_LENGTH]; //luuk_goal.cpp
extern RestartTypes _restart;  //luuk_db.cpp
extern bool _next_game_msg;//luuk_db.cpp, next game start at/game ends at
extern time_t _start_time;
extern time_t _end_time;
extern uint _game_id;//db actual game
extern Money _target_goal;
extern uint _max_comp;
extern bool _citybuilder;
extern bool _adminonly;

void IRC_Message(std::string msg); //luuk_db.cpp

void CV_StartOpenTTD(); //openttd.cpp
void CV_StopOpenTTD(); //openttd.cpp

void CV_MakeNewGame(); //network.cpp
void CV_MonthlyLoop(); //network_server.cpp
void CV_YearlyLoop(); //network_server.cpp
void CV_DailyLoop();
void CV_Frame(); //network_server.cpp
bool CV_CheckTimeEnd(); //luuk_goal.cpp

void CV_SaveGameWithDate(int type); //luuk_db.cpp

void CV_Points(Company *c, int rank, Points *points); //luuk_goal.cpp

void CV_ParseValue(double value, char * ms); //luuk_goal.cpp, luuk_db.cpp
void CV_SetEnd(); //luuk_goal.cpp
void CV_Join(NetworkClientInfo *ci); //network_server.cpp
void CV_ChangeName(NetworkClientInfo *ci, char * client_name); //network_server.cpp

bool CV_Precommand(CommandPacket *cp, const NetworkClientInfo *cs);//network_server.cpp
void CV_NewComp(NetworkClientInfo *ci); //company_cmd.cpp
void CV_CompanyBankrupt(Company *c); //company_cmd.cpp
void CV_ClientToCompany(NetworkClientInfo *ci, CompanyID toCompany_id); //network_server.cpp
void CV_CompanyRenamed(int c_index); //company_cmd.cpp
void CV_SavedDec(int companyid); //network_server.cpp
void CV_CompanySanityCheck(NetworkClientInfo *ci); //network_server.cpp

void CV_Subsidised(CompanyID cid); //subsidy.cpp
void CV_Factory(const IndustrySpec *indspec, const Industry *ind); //industry_cmd.cpp
void CV_FoundTown(const Town *t); //town_cmd.cpp

void CV_ResetmeCheck(); //network_server.cpp

int CV_ActiveCompanyCount(); //luuk_db.cpp

void CV_SendIRC(const char * msg, ClientID from_id, bool allowServer = false, bool dbgcol = false, bool command = false);

void CV_Parse_irc(std::string priv_command, std::string priv_name, int role, bool priv_from_channel); //bot.cpp
void CV_SendIRCPriv(std::string name, std::string msg); //console.cpp

void CV_MessageTerraform(const Company *c); //terraform_cmd.cpp

void CV_AfterMapGenerationOrLoad(); //openttd.cpp
void CV_AfterMapLoad(); //openttd.cpp
void CV_TownLoad(Town *t); //town_cmd.cpp
void CV_CompanyLoad(Company *c); //company_cmd.cpp

int CV_GetClientCount(CompanyID company); //network_server.cpp

uint32 CV_GetMaxTownSize(); //town_cmd.cpp

void CB_ResetCompanyStuff(CompanyID company); //network_server.cpp

void CV_ShowTargetMessage(int from_id); //luuk_goal.cpp
//chatcommandfunc
bool ChatCommandCheck(const char * message, NetworkClientInfo *ci, bool from_irc, int irc_id, bool direct, bool FromChannel); //network_server.cpp

#endif /* LUUK */
