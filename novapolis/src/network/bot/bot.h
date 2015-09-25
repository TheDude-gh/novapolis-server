#ifndef LUUK_BOT_H
#define LUUK_BOT_H

/*
** IRC Bot Base Class
** Derive a class from this one, and override the chatHandler function
*/
#include "../../stdafx.h"
#include <string>
#include <list>

enum IrcBotState {
	IRCBOT_NONE = 0,
	IRCBOT_STARTING,
	IRCBOT_STOPPING,
	IRCBOT_STOPPED,
	IRCBOT_RUNNING,
	IRCBOT_RESTART,
	IRCBOT_NOCONNECT,
	IRCBOT_RECONNECT,
	IRCBOT_INTERRUPTED,
	IRCBOT_DISCONNECT,
	IRCBOT_DISABLED, //thread null
};

class Bot
{
public:

	Bot(std::string name);
	~Bot();

	bool startrequest;
	bool stoprequest;
	bool restartrequest;
	bool restarting;
	bool running;
	int startnow;
	IrcBotState ircstate;

	bool start;
	bool mustrun;
	bool stopthreadrequest;
	bool waitingforstop;
	bool priv_from_channel; //false - from game or private to server; true - from channel
	std::string name; // the bot's name
	std::string priv_name;
	std::string priv_command;

	void FrameLoop();
	const char * ErrorMessage();
	bool Connect(std::string server, std::string port); // connects and identifies the bot on the server
	void Quit(std::string msg);
	void Join(std::string channel, std::string channel_pw); // joins a channel
	//puts recv()'d data into the recvBuffer, extracts any complete messages and sends them to MessageHandler()
	void Receive();
	bool GetConnected(); // returns connected private var
	std::string GetErrorMessage(); // returns object error
	std::string GetStatusMessage(); //returns status
	void Notice(std::string name,std::string msg);
	void SendToChannel(std::string name,std::string msg);
	void SendTo(std::string name, std::string msg);

private:
	bool connected; // if the bot is connected
	int msgCount;
	std::list<std::string> irc_msgs;
	int sock; // socket descriptor

	void SendAll(std::string toSend); // sends data to server
	std::string recvBuffer; // holds anything recv()'d from the server that is not ready to be processed
	std::string errorMessage; // object status
	// handles messages received by the server, called by Receive() when it finds a message in the received data
	void MessageHandler(std::string message);
	// meant to be overridden, is called when chat messages are received from the server
	void ChatHandler(std::string senderName, std::string channelName, std::string text);
	void PrivHandler(std::string senderName, std::string text);
};

#endif
