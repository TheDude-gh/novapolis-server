// function and class documentation are in bot.h
#include "bot.h"
#include "../../debug.h"
#include "../luuk.h"
#include "../../settings_type.h"	//settings
#include "../../console_func.h"	//IConsolePrintF
#include "../network_func.h"	//IConsolePrintF
// C stuff
#include "../core/os_abstraction.h" // sockets
#include <string.h> // memset

using namespace std;

Bot::Bot(string name)
{
	this->mustrun = false;
	this->startrequest = false;
	this->stoprequest = false;
	this->restartrequest = false;
	this->restarting = false;
	this->waitingforstop = false;
	this->stopthreadrequest = false;
	this->startnow = 0;

	this->connected = false;
	this->name = name;
	this->sock = -1;
	this->recvBuffer = "";
	this->start = true;
	this->priv_name = "";
	this->priv_command = "";
	this->priv_from_channel = false;
	this->msgCount = 0;
	this->ircstate = IRCBOT_NONE;
}

Bot::~Bot()
{
	// free memory
}
void Bot::FrameLoop()
{
	if(this->irc_msgs.size() > 20) this->irc_msgs.clear(); //too much messages, consider it SPAM and clear it
	this->msgCount = 0;
	while (!this->irc_msgs.empty() && this->msgCount < 5) {
		this->SendAll(this->irc_msgs.front());
		this->irc_msgs.pop_front();
		this->msgCount++;
	}
}
bool Bot::Connect(string server, string port)
{
	int sock = -1; // used to actually reference the socket
	struct addrinfo hints; // hints for getaddrinfo
	struct addrinfo *saddr_list = NULL; // server addr linked list
	struct addrinfo *saddr_node = NULL; // used for iteration through list

	// set up the hint struct for getaddrinfo() to fill in server address struct
	memset(&hints, 0, sizeof(hints)); // make sure it's empty
	hints.ai_family = AF_UNSPEC; // ipv4 or 6, don't care
	hints.ai_socktype = SOCK_STREAM; // tcp
	hints.ai_flags = AI_PASSIVE; // auto-fill ip

	if (getaddrinfo(server.c_str(), port.c_str(), &hints, &saddr_list) != 0) {
		this->errorMessage = "addrinfo error";
		return false;
	}

	// walk the saddr linked list to find correct addr to use
	saddr_node = saddr_list;
	while (saddr_node != NULL) {
		// set up the socket descriptor
		sock = socket(saddr_node->ai_family, saddr_node->ai_socktype, saddr_node->ai_protocol);

		// see if correct node was found
		if (sock != -1) {
			// Success! Now connect to it
			if (connect(sock, saddr_node->ai_addr, saddr_node->ai_addrlen) != 0) {
				this->errorMessage = "connect() failure";
				return false;
			}
			else {
				SetNonBlocking(sock);
				// Success! No need to stay in loop now
				freeaddrinfo(saddr_list);
				saddr_list = NULL;
				saddr_node = NULL;
			}
		}
		else {
			// node wasn't found, go to next
			saddr_node = saddr_node->ai_next;
		}
	}

	// no valid node was found in the list
	if (sock == -1) {
		this->errorMessage = "couldn't connect";
		return false;
	}

	// identify with server
	this->sock = sock;
	this->SendAll("NICK " + this->name + "\r\n");
	this->SendAll("USER " + this->name + " 0 * :" + this->name + "\r\n");

	this->connected = true;
	return true;
}

void Bot::Join(string channel, string channel_pw)
{
	this->irc_msgs.clear();
	this->SendAll("JOIN " + channel + " " + channel_pw + "\r\n");
}

void Bot::Quit(string msg)
{
	this->irc_msgs.clear();
	this->SendAll("QUIT :" + msg + "\r\n");
	DEBUG( ircbot, 0, "IRC Connection will be closed %d", GET_LAST_ERROR() );
	// After sending QUIT, some message will be received like ERROR or QUIT : it will be time to close socket
	// Or when calling receive() with socket close from host will produce an error
	this->running = false;
}

void Bot::Receive()
{
	// get data
	const int bufferSize = 1024; // local buffer for this function
	char buffer[bufferSize + 1];

	memset(buffer, 0, bufferSize);

	ssize_t res = recv(this->sock, buffer, bufferSize, 0);
	if (res == -1) {
		int err = GET_LAST_ERROR();
		if (err != EWOULDBLOCK) {
			/* Something went wrong... (104 is connection reset by peer) */
			//if (err != 104) DEBUG(net, 0, "recv failed with error %d", err);
			DEBUG( ircbot, 0, "Connection lost res:%d err:%d close %d", (int)res, err, close( this->sock ) );
			this->irc_msgs.clear();
			this->connected = false;
			return;
		}
		/* Connection would block */
		return;
	}
	if (res == 0) {
		/* Client/server has left */
		DEBUG( ircbot, 0, "Connection lost res:%d err:%d close %d", (int)res, GET_LAST_ERROR(), close( this->sock ) );
		this->irc_msgs.clear();
		this->connected = false;
		return;
	}

	// add it to the bot's receive buffer
	this->recvBuffer += buffer;

	// parse any messages sent, deleting them from the receive buffer
	size_t endOfMessage = this->recvBuffer.find("\r\n");
	while (endOfMessage != string::npos) {
		// handle it
		this->MessageHandler(this->recvBuffer.substr(0, endOfMessage));

		// remove this message from the buffer
		this->recvBuffer.erase(0, endOfMessage + 2);

		// find end of next message
		endOfMessage = this->recvBuffer.find("\r\n");
	}
}

const char * Bot::ErrorMessage( void )
{
	return this->errorMessage.c_str();
}

void Bot::MessageHandler(string message)
{
	DEBUG( ircbot, 4, "->%s", message.c_str() );
	// reply to server PINGs
	if (message.substr(0, 4) == "PING")	{
		this->SendAll("PONG " + message.substr(5, message.length()) + "\r\n");
		//return;
	}

	// send chat messages to the chatHandler
	// note: this doesn't handle private messages, only messages to channels
	//message to channel
	if(message.find("PRIVMSG #") != string::npos) {

		//command in public channel
		if (message.find(" :!") != string::npos){
			DEBUG( ircbot, 4, "channel command SKIP-> %s", message.c_str());
			// find sender's name
			string sender = message.substr(1, message.find("!") - 1);
			// remove unneeded info
			message.erase(0, message.find("PRIVMSG") + 1);
			// remove unneeded info
			message.erase(0, message.find(":") + 1);

			// what is left should be just the chatter's message
			string chatMessage = message;
			this->priv_from_channel = true;
			this->PrivHandler(sender, chatMessage);
			return; //dont show in game
		}
		//dont show messages from channel commands in game
		if (message.find("<CMD>") != string::npos) return;
		// find sender's name
		string sender = message.substr(1, message.find("!") - 1);
		// remove unneeded info
		message.erase(0, message.find("#"));
		// find channel
		string channel = message.substr(0, message.find(":") - 1);
		// remove unneeded info
		message.erase(0, message.find(":") + 1);
		// what is left should be just the chatter's message

		// <name><colour> message, we want to erase <colour>
		size_t colstart = message.find("><");
		if(colstart != string::npos){
			size_t colend = message.find(">", colstart + 1);
			if(colend != string::npos) message.erase(colstart, (colend - colstart));
		}
		size_t dbgcol = message.find("\3");
		if(dbgcol != string::npos){
			message.erase(dbgcol, 3);
			size_t dbgcol2 = message.find("\3");
			if(dbgcol2 != string::npos){
				message.erase(dbgcol2, 1);
			}
		}

		string chatMessage = message;

		this->ChatHandler(sender, channel, chatMessage);
		return;
	}
	 //private message to server (user)
	if (message.find("PRIVMSG ") != string::npos) {
		// find sender's name
		string sender = message.substr(1, message.find("!") - 1);
		// remove unneeded info
		message.erase(0, message.find("PRIVMSG") + 1);
		// remove unneeded info
		message.erase(0, message.find(":") + 1);
		// what is left should be just the chatter's message
		string chatMessage = message;
		this->PrivHandler(sender, chatMessage);
		return;
	}
	//NAMES command
	if (message.find(" 353 ") != string::npos && !this->priv_name.empty() && !this->priv_command.empty()) {
		// remove unneeded info
		message.erase(0, message.find(" 353 ") + 1);
		// remove unneeded info
		message.erase(0, message.find(":"));
		size_t name = message.find(priv_name);
		int role = IRC_NONE;
		if (name != string::npos) {
			// + voice, & half op, @ op, ~ owner
			if (message[name - 1] == '+') {
				role = IRC_MOD;
			}
			else if (message[name - 1] == '~' || message[name - 1] == '&' ||  message[name - 1] == '@') {
				role = IRC_ADMIN;
			}
			CV_Parse_irc(this->priv_command, this->priv_name, role, this->priv_from_channel);
		}

		this->priv_name = "";
		this->priv_command = "";
		this->priv_from_channel = false;
		return;
	}
	//server identification
	if (message.find( "042 ") != string::npos) {
		this->SendAll("PRIVMSG nickserv :identify " + (string)_settings_client.network.irc_name_pw + "\r\n");
		this->Join( _settings_client.network.irc_channel, _settings_client.network.irc_channel_pw );
		return;
	}
}
bool Bot::GetConnected()
{
	return this->connected;
}

string Bot::GetErrorMessage()
{
	return this->errorMessage;
}

string Bot::GetStatusMessage()
{
	string statusmsg("ircstate: ");

	switch(this->ircstate){
		case IRCBOT_NONE:        statusmsg.append("Status quo"); break;
		case IRCBOT_STARTING:    statusmsg.append("Starting"); break;
		case IRCBOT_STOPPING:    statusmsg.append("Stopping"); break;
		case IRCBOT_STOPPED:     statusmsg.append("Stopped"); break;
		case IRCBOT_RUNNING:     statusmsg.append("Running"); break;
		case IRCBOT_RESTART:     statusmsg.append("Restarting"); break;
		case IRCBOT_NOCONNECT:   statusmsg.append("No connection established"); break;
		case IRCBOT_RECONNECT:   statusmsg.append("Reconnecting"); break;
		case IRCBOT_INTERRUPTED: statusmsg.append("Interrupted while connected"); break;
		case IRCBOT_DISCONNECT:  statusmsg.append("Disconnected"); break;
		case IRCBOT_DISABLED:    statusmsg.append("Disabled"); break;
	}
	statusmsg.append(this->errorMessage);
	return statusmsg;
}

void Bot::SendAll(string toSend)
{
	if (this->msgCount >= 5) {
		this->irc_msgs.push_back(toSend);
		return;
	}
	this->msgCount++;

	DEBUG( ircbot, 4, "<-%s", toSend.c_str() );

	int bytesSent = 0;
	int messageLength = strlen(toSend.c_str());

	// if bytesSent doesn't match up with length of string we tried to send,
	// send() didn't send it all
	do {
		bytesSent += send(this->sock, toSend.c_str() + bytesSent, messageLength - bytesSent, 0);
	}
	while (bytesSent < messageLength);
}
void Bot::Notice(string name, string msg)
{
	if (this->connected) {
		this->SendAll("NOTICE " + (string)_settings_client.network.irc_channel + " :<" + name + "> " + msg + "\r\n");
	}
}
void Bot::SendToChannel(string name, string msg)
{
	if (this->connected) {
		this->SendAll("PRIVMSG " + (string)_settings_client.network.irc_channel + " :<" + name + "> " + msg + "\r\n");
	}
}
void Bot::SendTo(string name, string msg)
{
	if (this->connected) {
		this->SendAll("PRIVMSG " + name + " :" + msg + "\r\n");
	}
}
void Bot::ChatHandler(string senderName, string channelName, string text)
{
	size_t found = text.find("ACTION ");
	if (found != string::npos) {
		if (text.length() > 9) {
			text.erase(0, 8);
			text.erase(text.length() - 1, text.length());
		}
	}
	std::string msg = "<" + senderName + "> " + text;
	NetworkServerSendBroadChatIRC(msg.c_str());
}
void Bot::PrivHandler(string senderName, string text)
{
	size_t found = text.find("ACTION ");
	if (found != string::npos) {
		if (text.length() > 9) {
			text.erase(0, 8);
			text.erase(text.length() - 1, text.length());
		}
	}
	this->priv_name = senderName;
	this->priv_command = text;
	if (this->connected) {
		this->SendAll("NAMES " + (string)_settings_client.network.irc_channel + "\r\n");
	}
}
