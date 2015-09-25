#include "luuk_cb.h"
#include "luuk.h"
#include "luuk_db.h"
#include "luuk_goal.h"
#include "luuk_msg.h"

#include "../landscape.h"	//snowline
#include "../cargotype.h"	//CargoID
#include "../console_func.h"	//IConsolePrintF
#include "../strings_func.h"	//SetDParam
#include "table/strings.h"	//STRINGS
#include "../command_func.h"	//DoCommandP
#include "../company_func.h"	//SetLocalCompany
#include "../date_func.h"	//_date
#include <list>
#include <string>//win
#include "../signs_base.h"
//#include "../debug.h"

struct CargoX
{
	int id;
	int from;
};

std::list<CargoX> _sorted_cargoes_from;

void CB_RegMsg(DestType destType, int dest, Town *t);
uint16 CB_GetTownString(uint32 population);
void CB_TownStringChange(Company *c);
uint CB_GetMaxTownStorage(uint32 population, CargoID id);
int CB_GetTownReq(uint32 population, CargoID cargo);
void CB_SendCityGrowthMsg(bool mPublic, byte companyID, int from_index, Town *t);

enum CBReqMiss {
	MISSING_FRESH,    ///< Town is missing fresh food or water
	MISSING_SERVICE,  ///< Town is missing service
	MISSING_CARGO,    ///< Town is missing any required supply
};

extern Company *DoStartupNewCompany(bool is_ai, CompanyID company = INVALID_COMPANY);

//_days_this_month is updated on new month, after CB_UpdateTownStorage()
uint _days_this_month = 31;
static const uint days_in_month[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

uint CB_TOWN_REQ[NUM_CARGO] = {};
uint CB_TOWN_REQ_FROM[NUM_CARGO] = {};
uint CB_TOWN_REQ_DECAY[NUM_CARGO] = {};
char CB_CARGOMSG[NUM_CARGO][32] = {};

void CB_ResetTownRequirements(){
	for (uint i = 0; i < NUM_CARGO; i++) {
		CB_TOWN_REQ[i] = 0;
		CB_TOWN_REQ_FROM[i] = 0;
		CB_TOWN_REQ_DECAY[i] = 0;
		CB_CARGOMSG[i][0] = '\0';
	}
}

void CB_SetTownDemands(CargoID cargo, uint amount, uint population, uint decay)
{
	const CargoSpec *cs = CargoSpec::Get(cargo);
	if(!cs->IsValid()) return;

	CB_TOWN_REQ[cargo] = amount;
	CB_TOWN_REQ_FROM[cargo] = population;
	CB_TOWN_REQ_DECAY[cargo] = decay;

	char csname[64];
	GetString(csname, cs->name, lastof(csname));
	strecpy(CB_CARGOMSG[cargo], csname, lastof(CB_CARGOMSG[cargo]));
}

//public function for next requirement cargo and pop
int CB_GetTownNextCargo(uint32 population)
{
	CargoID nextcargo = CT_INVALID;
	uint nextpop = UINT_MAX;
	for (uint i = 0; i < NUM_CARGO ; i++) {
		if(CB_TOWN_REQ_FROM[i] > population && CB_TOWN_REQ_FROM[i] < nextpop){
			nextpop = CB_TOWN_REQ_FROM[i];
			nextcargo = i;
		}
	}
	return (int)nextcargo;
}
//public function for GS amount pickup
int CB_GetTownReqAmount(uint32 population, CargoID cargo)
{
	return CB_GetTownReq(population, cargo);
}
//public
uint CB_GetCargoReq(CargoID cargo){
	return CB_TOWN_REQ[cargo];
}
//public
uint CB_GetCargoReqFrom(CargoID cargo)
{
	return CB_TOWN_REQ_FROM[cargo];
}
//public
uint CB_GetCargoDecay(CargoID cargo)
{
	return CB_TOWN_REQ_DECAY[cargo];
}
void CB_UpdateDaysThisMonth(Month month){
	Year year = _cur_year;
	if(month > 11){ //if asked for out of bounds, adjust time to previous DEC
		month = 11;
		year--;
	}

	uint leap = 0;
	if(month == 1 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)){
		leap = 1;
	}
	_days_this_month = days_in_month[month] + leap;
}
int CB_GetTownReq(uint32 population, CargoID cargo)
{
	if (CB_TOWN_REQ[cargo] > 0 && population >= CB_TOWN_REQ_FROM[cargo]) {
		return (population * CB_TOWN_REQ[cargo] * _days_this_month) / (31000); // (pop * req / 1000) * days/31
	}
	return 0;
}
uint CB_GetMaxTownStorage(uint32 population, CargoID cargo) {
	return (uint)(population * CB_TOWN_REQ[cargo] * _settings_client.network.town_storage / 1000);
}
void CB_TownReqSomethingMsg(Town *t)
{
	//Congratulations! Your town has grown beyond %i population. It requires DIAMONDS for further growth
	if (_settings_client.network.goal != CITYBUILDER || t->owner_company == NULL) return;
	for (uint i = 0; i < NUM_CARGO; i++) {
		if (!t->cargo[i] && t->cache.population >= CB_TOWN_REQ_FROM[i] && CB_TOWN_REQ[i] > 0) {
			CV_TeamMessage(MSG_MILESTONE, t->owner, "is", CB_TOWN_REQ_FROM[i], CB_CARGOMSG[i]);
			t->cargo[i] = true;
		}
	}
}
void CB_UpdateTownStorage(Town *t)
{
	t->growing = true;
	t->growtype = 0;
	if (!HasBit(t->flags, TOWN_IS_GROWING)) { //dont grow if not funded or missing transportation
		t->growing = false;
		SetBit(t->growtype, MISSING_SERVICE);
	}
	if (t->owner == INVALID_COMPANY){ //dont grow unowned towns
		t->growing = false;
		return;
	}
	for (uint i = 0; i < NUM_CARGO ; i++) {
		if(CB_TOWN_REQ[i] <= 0) continue; //skip if cargo not required

		t->storage[i] += t->new_act_cargo[i]; // add accumulated last month
		t->storage[i] -= CB_GetTownReq(t->cache.population, i); // substract monthly spenditure:
		t->storage[i] = min((int)CB_GetMaxTownStorage(t->cache.population, i), t->storage[i]); // check no max storage is overridden.
		//enough?
		if (t->storage[i] < 0) {
			t->growing = false;
			t->storage[i] = 0;
			SetBit(t->growtype, MISSING_CARGO);
		}
		//decay
		if (CB_TOWN_REQ_DECAY[i] == 100 && t->storage[i] > 0) {
			t->storage[i] = 1; //1 for missing supplies when decay is 100% !!! to not show in missing supplies
		}
		else {
			t->storage[i] *= (100 - CB_TOWN_REQ_DECAY[i]);
			t->storage[i] /= 100;
		}
		//reset accepted
		t->act_cargo[i] = t->new_act_cargo[i];
		t->new_act_cargo[i] = 0;
	}
	//check fresh food and water
	if ((
		_settings_game.game_creation.landscape == LT_TROPIC
			&& t->cache.population > 60
			&& GetTropicZone(t->xy) == TROPICZONE_DESERT
			&& (t->received[TE_FOOD].old_act <= 0 || t->received[TE_WATER].old_act <= 0))
		|| (
		_settings_game.game_creation.landscape == LT_ARCTIC
			&& t->cache.population > 90
			&& TilePixelHeight(t->xy) >= GetSnowLine()
			&& t->received[TE_FOOD].old_act <= 0)
	){
		t->growing = false;
		SetBit(t->growtype, MISSING_FRESH);
	}
}

void CB_SendCityGrowthMsg(DestType destType, int dest, byte companyID, Town *t)
{
	std::string noStorage = "";
	CargoX c;
	std::list<CargoX>::iterator it;
	for (it = _sorted_cargoes_from.begin(); it != _sorted_cargoes_from.end(); ++it) {
		c = *it;
		if (CB_TOWN_REQ[c.id] > 0 && (t->cache.population >= CB_TOWN_REQ_FROM[c.id])) {
			if (CB_TOWN_REQ_DECAY[c.id] == 100) {
				noStorage.append(DB_LoadMessage(MSG_DELIVERED, "sii", CB_CARGOMSG[c.id], t->act_cargo[c.id], CB_GetTownReq(t->cache.population, c.id)));
			}
			else {
				CV_Message(destType, dest, MSG_STORAGE, "siiii",
					CB_CARGOMSG[c.id], t->storage[c.id],
					(t->storage[c.id]) * 100 / (CB_GetMaxTownStorage(t->cache.population, c.id) + 1),
					t->act_cargo[c.id], CB_GetTownReq (t->cache.population, c.id));
			}
		}
	}
	if (!noStorage.empty()) {
		CV_Message(destType, dest, noStorage.c_str());
	}
}

void CB_SendCityGrowthInfo(DestType destType, int dest, byte companyID)
{
	Company *c = Company::GetIfValid(companyID);
	if (destType == DESTTYPE_CLIENT && c == NULL) {
		CV_ClientMessage(MSG_INVALID_COMP, dest);
		return;
	}
	if(c == NULL) return;

	if(c->town_owned == NULL){
		CV_Message(destType, dest, MSG_CLAIM_ASK);
		return;
	}
	Town *t = c->town_owned;

	if (t->owner == companyID) {
		CV_Message(destType, dest, MSG_TOWN_INFO, "ti", (uint)t->index, t->cache.population);
		CB_SendCityGrowthMsg(destType, dest, companyID, t);
		if (t->fund_buildings_months != 0 ) {
			CV_Message(destType, dest, MSG_FUNDED, "i", t->fund_buildings_months);
		}
		if (!t->growing) {
			CB_RegMsg(destType, dest, t);
		}
		else {
			CV_Message(destType, dest, MSG_TOWN_GROW, "iii", t->growth_rate + 1, (abs(t->growth_rate - 420)) * 100 / 419, t->grow_counter + 1);
		}
	}
}

void CB_RegMsg(DestType destType, int dest, Town *t)
{
	bool semi = false;
	std::string supply = "";
	std::string out = DB_LoadMessage(MSG_TOWN_NOGROW, "m", HasBit(t->flags, TOWN_IS_GROWING) ? MSG_EMPTY : MSG_FRESH_NEED);

	const CargoSpec *food = FindFirstCargoWithTownEffect(TE_FOOD);
	CargoID first_food_cargo = (food != NULL) ? food->Index() : (CargoID)CT_INVALID;
	const CargoSpec *water = FindFirstCargoWithTownEffect(TE_WATER);
	CargoID first_water_cargo = (water != NULL) ? water->Index() : (CargoID)CT_INVALID;

	//check for fresh food and water
	if (_settings_game.game_creation.landscape == LT_TROPIC && GetTropicZone(t->xy) == TROPICZONE_DESERT && t->cache.population > 60)
	{
		//fresh water and food
		if (t->received[TE_FOOD].old_act <= 0) {
			supply.append(DB_LoadMessage(MSG_FRESH) + " " + CB_CARGOMSG[first_food_cargo]);
			semi = true;
		}
		else first_food_cargo = CT_INVALID; //if fresh, save it as INVALID to check for amount later

		if (t->received[TE_WATER].old_act <= 0) {
			if(semi) supply.append(", ");
			else semi = true;
			supply.append(DB_LoadMessage(MSG_FRESH) + " " + CB_CARGOMSG[first_water_cargo]);
		}
		else first_water_cargo = CT_INVALID; //if fresh, save it as INVALID to check for amount later
	}
	else if (_settings_game.game_creation.landscape == LT_ARCTIC && TilePixelHeight(t->xy) >= GetSnowLine() && t->cache.population > 90)
	{
		if(t->received[TE_FOOD].old_act <= 0){
			supply.append(DB_LoadMessage(MSG_FRESH) + " " + CB_CARGOMSG[first_food_cargo]);
			semi = true;
		}
		else first_food_cargo = CT_INVALID; //if fresh, save it as INVALID to check for amount later
	}
	else{
		first_food_cargo = CT_INVALID;
		first_water_cargo = CT_INVALID;
	}

	CargoX c;
	std::list<CargoX>::iterator it;
	for (it = _sorted_cargoes_from.begin(); it != _sorted_cargoes_from.end(); ++it) {
		c = *it;
		//missing certain supplies
		if(c.id != first_food_cargo && c.id != first_water_cargo && t->storage[c.id] <= 0 && CB_TOWN_REQ[c.id] > 0
			&& t->cache.population >= CB_TOWN_REQ_FROM[c.id])
		{
			if(semi) supply.append(", ");
			else semi = true;
			supply.append(CB_CARGOMSG[c.id]);
		}
	}
	if (supply.empty()) {
	   supply = DB_LoadMessage(MSG_TOWN_BLANK);
	}
	out.append(supply);

	CV_Message(destType, dest, out.c_str());
}
void CB_CheckCityGrowth()
{//warn all without a city to get one:
	Company *c;
	FOR_ALL_COMPANIES(c) {
		if(c->town_owned == NULL){
			CV_TeamMessage(MSG_CLAIM_ASK, c->index);
			continue;
		}
		CB_SendCityGrowthInfo(DESTTYPE_TEAM, c->index, c->index);
	}
}
void CB_UpdateTownStrings() {
	Company *c;
	FOR_ALL_COMPANIES(c) {
		if (c->town_owned != NULL) {
			CB_TownStringChange(c);
		}
	}
}

uint16 CB_GetTownString(uint32 population){
	if (population >= 2500) return MSG_TOWN_LVL4;
	else if (population >= 1000) return MSG_TOWN_LVL4;
	else if (population >= 500) return MSG_TOWN_LVL3;
	else if (population >= 250) return MSG_TOWN_LVL2;
	return MSG_TOWN_LVL1;
}

void CB_TownStringChange(Company *c)
{
	Town *t = c->town_owned;
	if(t == NULL) return;
	//if no change, return
	uint16 msg_id = CB_GetTownString(t->cache.population);
	if(c->oldpop == msg_id) return;
	c->oldpop = msg_id;

	char pres[MAX_LENGTH_PRESIDENT_NAME_CHARS] = " ";
	SetDParam(0, c->index);
	GetString(pres, STR_PRESIDENT_NAME, lastof(pres));
	std::string president = " ";
	president.append(pres);
	char townname [64] = "to";
	SetDParam(0, t->index);
	GetString(townname, STR_TOWN_NAME, lastof(townname));
	std::string new_town_name = DB_LoadMessage((int)msg_id).c_str();
	president.append(new_town_name);
	if (strncmp(townname, president.c_str(), MAX_LENGTH_PRESIDENT_NAME_CHARS) != 0) {
		NetworkSendCommand(0, t->index, 0, CMD_RENAME_TOWN, 0, president.c_str(), COMPANY_FIRST);
	}
}
void CB_PrepareMap()
{
	if (!Company::IsValidID(COMPANY_FIRST)) {
		DoStartupNewCompany(false);
	}
	Company *c = Company::Get(COMPANY_FIRST);
	c->current_loan = 0;
	c->colour = COLOUR_GREY;
	c->settings = _settings_client.company;
	c->money = UINT64_MAX >> 2;
	free(c->name);
	c->name = strdup(_settings_client.network.cb_company_name); //company name
	c->president_name = strdup(_settings_client.network.cb_president_name); //president name
	c->face = _settings_client.network.president_face;
	//IConsoleCmdExec("exec scripts/game_start.scr 0");
	SetLocalCompany(COMPANY_SPECTATOR);

	CompanyID old = _current_company;
	_current_company = COMPANY_FIRST;

	strecpy(_network_company_states[COMPANY_FIRST].password, "a", lastof(_network_company_states[COMPANY_FIRST].password));

	Town *t;
	FOR_ALL_TOWNS(t) {
		t->owner = INVALID_COMPANY;
		t->owner_company = NULL;
		if (t->larger_town) {
			if (!Sign::CanAllocateItem()) continue;
			Sign *si = new Sign(COMPANY_FIRST);
			int x = TileX(t->xy) * TILE_SIZE + TILE_SIZE;
			int y = TileY(t->xy) * TILE_SIZE + TILE_SIZE;

			si->x = x;
			si->y = y;
			si->z = GetSlopePixelZ(x, y);
			si->name = strdup("...::: City :::...");
			si->UpdateVirtCoord();
		}
	}

	_current_company = old;
	//set some patch only features for all companies - fixes bugs when map with more companies loaded
	FOR_ALL_COMPANIES(c){
		c->town_id = INVALID_TOWN;
		c->town_owned = NULL;
		c->idcompany = 0;
		c->oldpop = 0;
	}
}
// used to claim a city when a hq is built. forwarding packet and networkclientinfo for convenience.
bool CB_ClaimTown(CommandPacket *cp, const NetworkClientInfo *ci)
{
	Town *town = CalcClosestTownFromTile(cp->tile);
	if (DistanceManhattan(town->xy, cp->tile) > 10) {
		CV_ClientMessage(MSG_CLAIM_DIST, ci->client_id);
		return false;
	}
	if (town->owner == ci->client_playas) { //own town, relocating HQ
		return true;
	}
	if (town->owner != INVALID_COMPANY && town->owner != ci->client_playas) {
		CV_ClientMessage(MSG_CLAIM_NOTFREE, ci->client_id, "t", (uint)town->index);
		return false;
	}
	if (town->larger_town) {
		CV_ClientMessage(MSG_CLAIM_CITY, ci->client_id);
		return false;
	}
	if (town->cache.population > _settings_client.network.cb_town_pop_claim) {
		CV_ClientMessage(MSG_CLAIM_POP, ci->client_id, "u", _settings_client.network.cb_town_pop_claim);
		return false;
	}
	else {//unclaim previous town if any
		Company *c = Company::GetIfValid(ci->client_playas);
		if (c != NULL) {
			if(c->town_owned != NULL){
				Town *oldtown = c->town_owned;
				CB_ResetClaimedTown(oldtown, c->index);
			}

			//claim new town.
			town->owner = c->index;
			town->owner_company = c;
			c->town_id = town->index;
			c->town_owned = town;
			c->oldpop = 0;

			//You successfully claimed {str} as your home town! For hints on how to make your city grow type !hint
			CV_TeamMessage(MSG_CLAIMED_TOWN, c->index, "t", (uint)town->index);
			CB_TownReqSomethingMsg(town);

			//{str} has claimed {str} as their home town!
			CV_BroadcastMessage(MSG_CLAIMED_ALL, "ct", (uint)c->index, (uint)town->index);
			//find the name of the company to list as owner
			CB_TownStringChange(c);
			return true;
		}
		return false;
	}
}

void CB_ResetClaimedTown(Town *t, byte company)
{
	for (uint i = 0; i < NUM_CARGO; i++) {
		t->cargo[i] = false;
		t->storage[i] = 0;
		t->act_cargo[i] = 0;
		t->new_act_cargo[i] = 0;
		t->total_act_cargo[i] = 0;
	}
	if(!_exit_game)	NetworkSendCommand(0, t->index, 0, CMD_RENAME_TOWN, NULL, NULL, (CompanyID)company);
	t->owner = INVALID_COMPANY;
	t->owner_company = NULL;
}

void CB_RenameSign(int signID, const char * text, byte company)
{
	NetworkSendCommand(0, signID, 0, CMD_RENAME_SIGN, 0, text, (CompanyID)company);
}

void CB_RemoveSign(unsigned int signID, byte company)
{
	CB_RenameSign(signID, "", company);
}

void CB_PlaceSign(TileIndex tile, const char * text, byte company)
{
	NetworkSendCommand(tile, 0, 0, CMD_PLACE_SIGN, 0, text, (CompanyID)company);
}

bool CV_SortCargoesByFrom(CargoX first, CargoX second)
{
	return (first.from < second.from);
}

void CB_SortCargoesByFrom(){
	_sorted_cargoes_from.clear();

	for (uint i = 0; i < NUM_CARGO ; i++) {
		CargoX c;
		c.id = i;
		c.from = CB_TOWN_REQ_FROM[i];
		_sorted_cargoes_from.push_back(c);
	}
	_sorted_cargoes_from.sort(CV_SortCargoesByFrom);
}

void CB_Hint(int from_id)
{
	CargoX c;
	std::list<CargoX>::iterator it;

	bool semi = false;
	std::string msg = DB_LoadMessage(MSG_REQUIRED);
	for (it = _sorted_cargoes_from.begin(); it != _sorted_cargoes_from.end(); ++it) {
		c = *it;
		if (CB_TOWN_REQ[c.id] > 0) {
			if (semi) msg.append(",  ");
			else semi = true;
			msg.append(DB_LoadMessage(MSG_CARGO_POP, "si", CB_CARGOMSG[c.id], CB_TOWN_REQ_FROM[c.id]));
		}
	}
	if (semi) CV_ClientMessage(msg.c_str(), from_id);
}
