#ifndef LUUK_CHATCMD_H
#define LUUK_CHATCMD_H

#include "../stdafx.h"
#include "network.h"
#include "network_type.h"
#include "network_base.h"
#include <map>

#define DEF_CHAT_CMD(function) static bool function(NetworkClientInfo *ci, bool from_irc, int from_id, int argc, char * argv[], bool toChannel = false)

typedef bool ChatCmdProc(NetworkClientInfo *ci, bool from_irc, int from_id, int argc, char * argv[], bool toChannel);

enum ChatCmdIrc {
	IRCGAME = 0, //can be called only from game
	IRCPRIV,     //can be called from game and query to server
	IRCCHANN,    //can be called from game, server or channel
};

class ChatCmd
{
public:
	ChatCmdProc	*ChatCommand;           // Command Name
	bool		hidden;                 // Command is hidden
	UserRoles   role;                   // Role needed to execute command
	bool		irc;                    // Command can be called from where
	ChatCmdIrc	calledFrom;             // From where a command can be called

	ChatCmd(ChatCmdProc *pChatCmdProc, bool phidden, UserRoles pRole, bool pirc, ChatCmdIrc pcalledFrom = IRCGAME){
		this->ChatCommand = pChatCmdProc;
		this->hidden = phidden;
		this->role = pRole;
		this->irc = pirc;
		this->calledFrom = pcalledFrom;
	}
};

typedef std::map<char *, ChatCmd *> ChatCommand;
typedef std::map<char *, ChatCmd *>::iterator ChatElement;
#endif
