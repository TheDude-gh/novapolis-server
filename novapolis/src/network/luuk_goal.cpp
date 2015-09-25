#include "luuk_goal.h"
#include "luuk.h"
#include "luuk_db.h"
#include "luuk_msg.h"

#include "../industry.h" //industry
#include "../train.h" //train
#include "../company_base.h" //FORALLCOMPANIES
#include "../date_func.h" //_date
#include "../strings_func.h" //SetDParam
#include "table/strings.h" //STRINGS
#include "../town.h" //FORALLTOWNS
#include "../aircraft.h" //Aircraft
#include "../station_base.h"
#include <time.h>
//#include "../debug.h"

int _sort_by = CV;
int _sort_by_sub = -1;
CompanyID _leader = INVALID_COMPANY; /* to display leader change(cid) */

uint CV_TrainWithIncome(const Company *c, Money profit);
uint CV_TrainWithIncomeXRC(const Company *c, int factor, uint num_engines);
uint CV_BusWithIncome(const Company *c, Money profit);
Money CV_Rating(const Company *c);
Money CV_CityBuilder(const Company *c);
Money CV_Trees(const Company *c);
Money CV_BalanceInOneYear(const Company *c, int years);
Money CV_DesertHero(const Company *c);
Money CV_AnnualTurnoverTrain(const Company *c);
Money CV_AnnualTurnoverRoad(const Company *c);
Money CV_AnnualTurnoverAir(const Company *c);
Money CV_AnnualTurnoverShip(const Company *c);
Money CV_CargoIncome(const Company *c, int cargo_type);
Money CV_CargoAmount(const Company *c, int cargo_type);
Money CV_CargoAmountIncome(const Company *c, int cargo_id);
Money CV_CargoTownAmount(const Company *c, int cargo_type);
Money CV_CargoAIValuables(const Company *c, int AmountOrIncome);
Money CV_LoanInOneYear(const Company *c);
Money CV_IncomeAir(const Company *c);
Money CV_Cargo(const Company *c);
Money CV_CalculateCompanyValue(const Company* c);
Money CV_Income(const Company *c);
Money CV_Ccargo(const Company *c);
Money CV_TotalIncome(const Company *c);
Money CV_balance(const Company *c);
Money CV_CargoMapPercent(const Company *c);
Money CV_TouristsGoodsFoodECS(const Company *c);
Money CV_Industry(const Company *c, int type, int layout);
Money CV_StationCargo(const Company *c, int type);

Money CV_DoubleIncomeYears(const Company *c);

bool CV_SortCompaniesByScore(Company *first, Company *second);
bool CV_SortCompaniesByGoal(Company *first, Company *second);
int CV_SendGoalMsg(DestType desttype, int dest, int rank, Company *c, int goal, int subgoal, bool withpoints = false, int points = 0, const char * players = "");

/**
* 1 - cv, 2 -ic, 3 -cargo
* send game score of all companies
*/
void CV_SendScore(DestType desttype, int dest, int goal, int subgoal)
{
	std::list<Company*> companies;
	std::list<Company*>::iterator it2;
	Company *c;
	FOR_ALL_COMPANIES(c) {
		if ((_settings_client.network.goal == CITYBUILDER && c->index == 0) || (c->exclude_rank && _settings_client.network.goal == goal)) {
			continue; //skip if (CB server company) OR (company excluded from the game goal)
		}
		companies.push_back(c);
	}
	if (companies.empty()) {
		CV_Message(desttype, dest, MSG_NO_COMPANIES);
	}
	_sort_by = goal;
	_sort_by_sub = subgoal;
	companies.sort(CV_SortCompaniesByGoal);
	int rank = 1;
	for (it2 = companies.begin(); it2 != companies.end(); ++it2) {
		if (rank == 1) {
			CV_Message(desttype, dest, MSG_STRING, "g", goal, subgoal, GM_LINE);
		}
		c = *it2;
		CV_SendGoalMsg(desttype, dest, rank, c, goal, subgoal);
		rank++;
	}
}

/* check for end game (goal, timetable or year) */
void CV_CheckScores()
{
	if (_game_end == -1) {
		//no goal and (time or game end) - QUEST or SANDBOX
		if (_settings_client.network.goal == 0) {   /* no goal */
			if ((_settings_client.network.use_timetable && CV_CheckTimeEnd()) ||  /* timetable */
				(_settings_client.network.game_length_years != 0 && (_settings_client.network.game_length_years + _settings_game.game_creation.starting_year <= _cur_year)) /* end year */
			){
				strecpy(_winner_name, "Time", lastof(_winner_name));
				CV_SetEnd();
			}
			return;
		}
		std::list<Company*> companies;
		std::list<Company*>::iterator it2;
		Company *c;
		FOR_ALL_COMPANIES(c) {
			if ((_settings_client.network.goal == CITYBUILDER && c->index == 0) || c->exclude_rank == true) {
				continue;
			}
			companies.push_back(c);
			c->goal_value_current = CV_CalculateCompanyGoalValue(c, _settings_client.network.goal, _settings_client.network.subgoal);
		}
		if (!companies.empty()) {
			companies.sort(CV_SortCompaniesByScore);
			c = *companies.begin();
			Money val = c->goal_value_current;
			//check for leader
			if (c->index != _leader) {
				_leader = c->index;
				CV_BroadcastMessage(MSG_LEADER, "c", (uint)c->index);
			}
			//check for end
			//(score is bigger than goal and no timetable) OR (time end) OR game end
			if (   (_settings_client.network.goal_value != 0 && (val >= _target_goal) && !_settings_client.network.use_timetable)
				|| (_settings_client.network.use_timetable && CV_CheckTimeEnd()) /*timetable*/
				|| (_settings_client.network.game_length_years != 0 && (_settings_client.network.game_length_years + _settings_game.game_creation.starting_year <= _cur_year)) /* end year */
				)
			{
				SetDParam(0, c->index);
				GetString(_winner_name, STR_COMPANY_NAME, lastof(_winner_name));
				char cValue[16];
				CV_ParseValue(val, cValue);
				CV_BroadcastMessage(MSG_EMPTY);

				std::string message = DB_LoadMessage(MSG_WIN_SCORE, "ssg", _winner_name, cValue, _settings_client.network.goal, _settings_client.network.subgoal, GM_UNITS);
				CV_BroadcastMessage(message.c_str());
				CV_SendIRC(message.c_str(), CLIENT_ID_SERVER, true, true);

				//save logged clients to scoring array
				Points points[MAX_COMPANIES];
				NetworkClientInfo *ci;
				FOR_ALL_CLIENT_INFOS(ci) {
					if (ci->player_id != 0 && Company::IsValidID(ci->client_playas)) {
						if(points[ci->client_playas].players >= 10) continue; //too much players in company
						points[ci->client_playas].playerid[points[ci->client_playas].players] = ci->player_id;
						points[ci->client_playas].players++;
					}
				}

				//reward points
				int rank = 1;
				int cid;
				for (it2 = companies.begin(); it2 != companies.end(); ++it2) {
					c = *it2;
					cid = (int)c->index;
					DB_GetClientsIds(c->index, &points[cid]); //add saved client to scoring array
					CV_Points(c, rank, &points[cid]); //calculate score
					if (points[cid].point > 0) {
						DB_UpdateCompanyGameAddPoints(c->idcompany, points[cid].point);
					}
					std::string players = DB_SaveClientGameClients(c->idcompany, c->index, points[cid]);
					CV_SendGoalMsg(DESTTYPE_BROADCAST, INVALID_CLIENT_ID, rank, c, _settings_client.network.goal, _settings_client.network.subgoal, true, points[cid].point, players.c_str());
					rank++;
				}
				CV_SetEnd();
			}
		}
		else {//no companies - time or game end
			if ((_settings_client.network.use_timetable && CV_CheckTimeEnd())   //timetable
				|| (_settings_client.network.game_length_years != 0 && (_settings_client.network.game_length_years + _settings_game.game_creation.starting_year <= _cur_year)) /* end year */
				)
			{
				strecpy(_winner_name, "Time", lastof(_winner_name));
				CV_SetEnd();
			}
		}
	}
}

// sort companies by CV, INCOME, CARGO, ... ( defined in global int sortBY )
//checkscores
bool CV_SortCompaniesByScore(Company *first, Company *second)
{
	return first->goal_value_current > second->goal_value_current;
}
//sendscores
bool CV_SortCompaniesByGoal(Company *first, Company *second)
{
	return CV_CalculateCompanyGoalValue(first, _sort_by, _sort_by_sub) > CV_CalculateCompanyGoalValue(second, _sort_by, _sort_by_sub);
}

// send game score of company
int CV_SendGoalMsg(DestType destType, int dest, int rank, Company *c, int goal, int subgoal, bool withpoints, int points, const char * players)
{
	char cValue[16];
	CV_ParseValue(CV_CalculateCompanyGoalValue(c, goal, subgoal), cValue);
	if (goal != 0 && goal == _settings_client.network.goal && subgoal == _settings_client.network.subgoal) {
		/* goal in year */
		char cValue2[16];
		Money difference = CV_CalculateCompanyGoalValue(c, goal, subgoal) - c->last_year_goal_value;
		if (difference >= 0) {
			cValue2[0] = '+';
			CV_ParseValue(difference, cValue2 + 1);
		}
		else {
			CV_ParseValue(difference, cValue2);
		}
		if(withpoints){
			std::string goalmsg;
			if(_settings_client.network.goal_value != 0 && !_settings_client.network.use_timetable){
				goalmsg = DB_LoadMessage(MSG_RESULT2, "icsgsTims", rank, (uint)c->index, cValue, goal, subgoal, GM_UNITS, cValue2, (uint)time(0) - c->realtime_start, points, MSG_POINTS, players);
			}
			else{
				goalmsg = DB_LoadMessage(MSG_RESULT, "icsgsims", rank, (uint)c->index, cValue, goal, subgoal, GM_UNITS, cValue2, points, MSG_POINTS, players);
			}
			CV_Message(destType, dest, goalmsg.c_str());
			if(rank == 1){
				CV_SendIRC(goalmsg.c_str(), CLIENT_ID_SERVER, true, true);
			}
		}
		else{
			CV_Message(destType, dest, MSG_RESULT, "icsgssss", rank, (uint)c->index, cValue, goal, subgoal, GM_UNITS, cValue2, "", "", "");
		}
	}
	else {
		CV_Message(destType, dest, MSG_GOAL_RESULT, "icsg", rank, (uint)c->index, cValue, goal, subgoal, GM_UNITS);
	}
	return points;
}

// print goal msg
void CV_Goal_Message(int from_id)
{
	int goal = _settings_client.network.goal;
	int subgoal = _settings_client.network.subgoal;
	if (goal != 0) {
		if (_settings_client.network.game_length_years != 0 && _settings_client.network.goal_value == 0) {	/* goal in year */
			CV_ClientMessage(MSG_GOAL, from_id, "gi", goal, subgoal, GM_GOAL2, _settings_client.network.game_length_years + _settings_game.game_creation.starting_year);
			CV_ShowTargetMessage(from_id);
		}
		else { /* goal ... */
			char svalue[16];
			CV_ParseValue((double)_target_goal, svalue);
			CV_ClientMessage(MSG_GOAL_INFO, from_id, "gsg", goal, subgoal, GM_GOAL, svalue, goal, subgoal, GM_UNITS);
		}
		CV_ClientMessage(MSG_SCORE_HELP, from_id);
	}
	else {
		CV_ClientMessage(MSG_STRING, from_id, "g", 0, -1, GM_LINE);
	}
}

Money CV_CalculateCompanyValue(const Company* c)
{
	Money value = 0;
	Vehicle *v;
	FOR_ALL_VEHICLES(v) {
		if (v->owner != c->index) continue;
		if (v->type == VEH_TRAIN || v->type == VEH_ROAD || v->type == VEH_SHIP
			|| (v->type == VEH_AIRCRAFT && Aircraft::From(v)->IsNormalAircraft())
		){
			value += v->value;
		}
	}
	value -= c->current_loan;
	value += c->money;
	return value;
}

Money CV_Income(const Company *c)
{
	Money temp = 0;
	temp += c->old_economy[0].income;
	temp += c->old_economy[1].income;
	temp += c->old_economy[2].income;
	temp += c->old_economy[3].income;
	return temp;
}

Money CV_AnnualIncome(const Company *c, uint year)
{
	Money income = 0;
	for (uint i = 7; i <= 10; i++) {
		income -= c->yearly_expenses[year][i];
	}
	return income;
}

Money CV_Cargo(const Company *c)
{
	return c->old_economy[0].delivered_cargo.GetSum<OverflowSafeInt64>();
}

Money CV_CalculateCityBuilderValue(const Company *c)
{
	Money temp = 0;
	switch(_settings_game.game_creation.landscape){
		case LT_ARCTIC: //c->cargo_income[CT_PASSENGERS] + c->cargo_income[CT_MAIL] + c->cargo_income[CT_GOODS] + c->cargo_income[CT_PAPER] + c->cargo_income[CT_FOOD] + c->cargo_income[CT_GOLD];
		case LT_TROPIC: //c->cargo_income[CT_PASSENGERS] + c->cargo_income[CT_MAIL] + c->cargo_income[CT_GOODS] + c->cargo_income[CT_WATER] + c->cargo_income[CT_FOOD] + c->cargo_income[CT_DIAMONDS];;
			temp += c->cargo_income[CT_FOOD];
		case LT_TEMPERATE:
			temp += c->cargo_income[CT_PASSENGERS] + c->cargo_income[CT_MAIL] + c->cargo_income[CT_GOODS] + c->cargo_income[CT_STEEL] + c->cargo_income[CT_VALUABLES];
	}
	return temp;
}

Money CV_Ccargo(const Company *c)
{
	uint temp = 0;
	for (uint j = 0; j < NUM_CARGO; j++) {
		temp += c->cargo_units[j];
	}
	return (Money)temp;
}

Money CV_TotalIncome(const Company *c)
{
	Money value = 0;
	for (uint j = 0; j < NUM_CARGO; j++) {
		value += c->cargo_income[j];
	}
	return value;
}

Money CV_balance(const Company *c)
{
	return c->money - c->current_loan;
}

Money CV_CargoMapPercent(const Company *c)
{
	Money temp = 0;
	uint sum = 0;

	Town *t;
	FOR_ALL_TOWNS(t) {
		sum += t->supplied[CT_PASSENGERS].old_max;
		sum += t->supplied[CT_MAIL].old_max;
	}
	Industry *i;
	FOR_ALL_INDUSTRIES(i) {
		sum += i->last_month_production[0];
		sum += i->last_month_production[1];
	}
	if(sum == 0) return temp;
	temp += c->old_economy[0].delivered_cargo.GetSum<OverflowSafeInt64>();
	temp += c->old_economy[1].delivered_cargo.GetSum<OverflowSafeInt64>();
	temp += c->old_economy[2].delivered_cargo.GetSum<OverflowSafeInt64>();
	temp += c->old_economy[3].delivered_cargo.GetSum<OverflowSafeInt64>();
	return (Money)(temp * 100 / sum / 12);
}

uint CV_TrainWithIncome(const Company* c, Money profit)
{
	CompanyID owner = c->index;
	uint count = 0;
	Vehicle *v;
	FOR_ALL_VEHICLES(v) {
		if (v->owner != owner) continue;
		if (v->type == VEH_TRAIN && v->IsPrimaryVehicle() && (v->GetDisplayProfitLastYearDirect() >= profit)) {
			count ++;
		}
	}
	return count;
}

uint CV_BusWithIncome(const Company* c, Money profit)
{
	CompanyID owner = c->index;
	uint count = 0;
	Vehicle *v;
	FOR_ALL_VEHICLES(v) {
		if (v->owner != owner) continue; //only pax or ECS tourists
		if (v->type == VEH_ROAD && (v->cargo_type == 0 || v->cargo_type == 31) && v->GetDisplayProfitLastYearDirect() >= profit) {
			count ++;
		}
	}
	return count;
}

Money CV_Rating(const Company *c)
{
	return (Money)c->old_economy[0].performance_history;
}

Money CV_Fac(const Company *c)
{
	return (Money)c->factories_count;
}
Money CV_Raw(const Company *c)
{
	return (Money)c->raw_industry_count;
}
Money CV_Sub(const Company *c)
{
	return (Money)c->subsidies_count;
}

Money CV_LoanInOneYear(const Company *c)
{
	if (c->current_loan == 0 && c->money > 0
		&& (c->inaugurated_year == _cur_year || (c->inaugurated_year == (_cur_year - 1) && _cur_month == 0))
		) return (Money)1;
	return (Money)0;
}

Money CV_IncomeAir(const Company *c)
{
	return c->income_air;
}

Money CV_CityBuilder(const Company *c)
{
	Town *t = c->town_owned;
	return (t != NULL) ? (Money)t->cache.population : (Money)0;
}

Money CV_Trees(const Company *c)
{
	return (Money)c->trees;
}

Money CV_BalanceInOneYear(const Company *c, int years)
{
	if (c->inaugurated_year >= _cur_year - years || (c->inaugurated_year == (_cur_year - 1 - years) && _cur_month == 0)) {
		return CV_balance(c);
	}
	return (Money)0;
}

uint CV_TrainWithIncomeXRC(const Company* c, int factor, uint num_engines)
{
	uint count = 0;
	Vehicle *v;
	if (factor <= 0 || num_engines < 1) return 0;
	FOR_ALL_VEHICLES(v) {
		if (v->owner != c->index) continue;
		if (v->type == VEH_TRAIN && (v->GetDisplayProfitLastYearDirect() >= (v->GetDisplayRunningCost() * factor))) {
			bool ok = true;
			uint engines_count = 0;
			Train *vv = Train::GetIfValid(v->index);
			if (vv) {
				for (Train *t = vv; t != NULL; t = t->Next()) { //check if it isnt new engine
					const Engine *e = Engine::GetIfValid(t->engine_type);
					if (e && e->GetPower() > 1) {
						CommandCost value(EXPENSES_NEW_VEHICLES, e->GetCost());
						if (t->value > value.GetCost() * 80 / 100) {
							ok = false;
							break;
						}
						engines_count++;
					}
				}
			}
			if (ok && engines_count >= num_engines) count++;
		}
	}
	return count;
}

Money CV_AllIncome(const Company *c, bool extraInfo, Money goal_value){
	Money cargo_count = 0;
	Money cargo_income_sum = 0;

	for (int i = 0; i < _sorted_standard_cargo_specs_size; i++) {
		const CargoSpec *cs = _sorted_cargo_specs[i];
		if (cs->IsValid()) {
			if(extraInfo) {
				if(c->cargo_income[cs->Index()] == 0) continue;

				char name[64];
				GetString(name, cs->name, lastof(name));

				char cValue[16];
				CV_ParseValue(c->cargo_income[cs->Index()], cValue);
				CV_TeamMessage(MSG_CURRENCY, c->index, "ss", name, cValue);
			}
			else {
				if(c->cargo_income[cs->Index()] >= goal_value) cargo_income_sum += goal_value;
				else cargo_income_sum += c->cargo_income[cs->Index()];
				cargo_count++;
			}
		}
	}
	return cargo_count != 0 ? (Money)(cargo_income_sum / cargo_count) : (Money)0;
}

Money CV_AllCargo(const Company *c, bool extraInfo, Money goal_value)
{
	Money cargo_count = 0;
	Money cargo_sum = 0;

	for (int i = 0; i < _sorted_standard_cargo_specs_size; i++) {
		const CargoSpec *cs = _sorted_cargo_specs[i];
		if (cs->IsValid()) {
			if(extraInfo) {
				if(c->cargo_units[cs->Index()] == 0) continue;

				char name[64];
				GetString(name, cs->name, lastof(name));

				char cValue[16];
				CV_ParseValue(c->cargo_units[cs->Index()], cValue);
				CV_TeamMessage(MSG_UNITS, c->index, "ss", name, cValue);
			}
			else {
				if((Money)c->cargo_units[cs->Index()] >= goal_value) cargo_sum += goal_value;
				else cargo_sum += (Money)c->cargo_units[cs->Index()];
				cargo_count++;
			}
		}
	}
	return cargo_count != 0 ? (Money)(cargo_sum / cargo_count) : (Money)0;
}

Money CV_DesertHero(const Company *c)
{
	uint temp = 0;
	if (_settings_game.game_creation.landscape == LT_TROPIC) {
		Town *t;
		FOR_ALL_TOWNS(t) {
			if (min(t->months_with_water[c->index], t->months_with_food[c->index]) > temp) {
				temp = min(t->months_with_water[c->index], t->months_with_food[c->index]);
			}
		}
	}
	return (Money)temp;
}

Money CV_AnnualTurnoverTrain(const Company *c)
{
	if (c->yearly_expenses[1][EXPENSES_TRAIN_INC] < c->yearly_expenses[0][EXPENSES_TRAIN_INC]) {
		return (Money)0 - c->yearly_expenses[1][EXPENSES_TRAIN_INC];
	}
	return (Money)0 - c->yearly_expenses[0][EXPENSES_TRAIN_INC];
}

Money CV_AnnualTurnoverRoad(const Company *c)
{
	if (c->yearly_expenses[1][EXPENSES_ROADVEH_INC] < c->yearly_expenses[0][EXPENSES_ROADVEH_INC]) {
		return (Money)0 - c->yearly_expenses[1][EXPENSES_ROADVEH_INC];
	}
	return (Money)0 - c->yearly_expenses[0][EXPENSES_ROADVEH_INC];
}

Money CV_AnnualTurnoverShip(const Company *c)
{
	if (c->yearly_expenses[1][EXPENSES_SHIP_INC] < c->yearly_expenses[0][EXPENSES_SHIP_INC]) {
		return (Money)0 - c->yearly_expenses[1][EXPENSES_SHIP_INC];
	}
	return (Money)0 - c->yearly_expenses[0][EXPENSES_SHIP_INC];
}

Money CV_AnnualTurnoverAir(const Company *c)
{
	if (c->yearly_expenses[1][EXPENSES_AIRCRAFT_INC] < c->yearly_expenses[0][EXPENSES_AIRCRAFT_INC]) {
		return (Money)0 - c->yearly_expenses[1][EXPENSES_AIRCRAFT_INC];
	}
	return (Money)0 - c->yearly_expenses[0][EXPENSES_AIRCRAFT_INC];
}

Money CV_TouristsGoodsFoodECS(const Company *c)
{
	Money value = UINT64_MAX >> 2;
	value = min(value, CV_CargoAmount(c, 31)); //tourists
	value = min(value, CV_CargoAmount(c, 5) * 2); //goods
	value = min(value, CV_CargoAmount(c, 11) * 10); //food
	return value;
}

Money CV_CargoAmount(const Company *c, int cargo_type)
{
	if (cargo_type >= 0 && cargo_type < NUM_CARGO && ::CargoSpec::Get(cargo_type)->IsValid()) {
		return (Money)c->cargo_units[cargo_type];
	}
	return (Money)0;
}

Money CV_CargoIncome(const Company *c, int cargo_type)
{
	if (cargo_type >= 0 && cargo_type < NUM_CARGO && ::CargoSpec::Get(cargo_type)->IsValid()) {
		return c->cargo_income[cargo_type];
	}
	return (Money)0;
}

Money CV_CargoAmountIncome(const Company *c, int cargo_id)
{
	int value = 0;
	int target = _settings_client.network.goal_value; //target amount
	int coefAI = 5000; //target total income is this times bigger than amount
	if (target > 0 && cargo_id >= 0 && cargo_id < NUM_CARGO && ::CargoSpec::Get(cargo_id)->IsValid()) {
		//return 0-100%, each half gives max 50%, 50*A/G + 50*I/(cf*G) => 50 * (cf * A + I) / (cf * target)
		value = min(50 * c->cargo_units[cargo_id] / target, 50) + min(50 * (int)c->cargo_income[cargo_id] / (coefAI * target), 50);
	}
	return (Money)value;
}

Money CV_CargoTownAmount(const Company *c, int cargo_type)
{
	if (c->town_owned != NULL && cargo_type >= 0 && cargo_type < NUM_CARGO && ::CargoSpec::Get(cargo_type)->IsValid()) {
		Town *t = c->town_owned;
		return (Money)t->total_act_cargo[cargo_type];
	}
	return (Money)0;
}

Money CV_CargoAIValuables(const Company *c, int AmountOrIncome){
	if (_settings_game.game_creation.landscape == LT_TEMPERATE && ::CargoSpec::Get(CT_VALUABLES)->IsValid()) {
		return (AmountOrIncome == 1) ? (Money)c->cargo_units[CT_VALUABLES] : c->cargo_income[CT_VALUABLES];
	}
	return (Money)0;
}

Money CV_Industry(const Company *c, int type, int layout)
{
	Money temp = 0;
	if (type >= NUM_INDUSTRYTYPES || layout >= 50 || type < -1 || layout < -1) return temp;
	if (type == - 1) {
		for (uint i = 0; i < NUM_INDUSTRYTYPES; i++) {
			for (uint j = 0; j < 50; j++) {
				temp += c->industry_count[i][j];
			}
		}
		return temp;
	}
	if (layout == - 1) {
		for (uint j = 0; j < 50; j++) {
			temp += c->industry_count[type][j];
		}
		return temp;
	}
	return (Money)c->industry_count[type][layout];
}

Money CV_StationCargo(const Company *c, int type)
{
	Money temp = 0;
	if (type < 0 || type >= NUM_CARGO) return temp;
	Station *s;
	FOR_ALL_STATIONS(s) {
		if (s->owner == c->index && s->goods[type].cargo.AvailableCount() > temp) {
			temp = s->goods[type].cargo.AvailableCount();
		}
	}
	return temp;
}

void CV_Check_Double_Income_Years(Company *c, Money first_year_income){
	if (CV_AnnualIncome(c, 1) > (CV_AnnualIncome(c, 2) * 2)) {
		c->double_income_years++;
	}
	else if (CV_AnnualIncome(c, 1) >= first_year_income) {
		c->double_income_years = 1;
	}
	else {
		c->double_income_years = 0;
	}
}

Money CV_DoubleIncomeYears(const Company *c)
{
	return (Money)c->double_income_years;
}

uint CV_AllWithIncome(const Company* c, bool extraInfo)
{
	uint counts[4];
	for (uint i = 0; i < 4; i++) counts[i] = 0;

	const Vehicle *v;
	FOR_ALL_VEHICLES(v) {//0 : trains, 1 : road vehicles, 2 : ships, 3 : planes
		if (v->owner == c->index && v->IsPrimaryVehicle() && v->GetDisplayProfitLastYear() >= (Money)1){
			counts[v->type]++;
		}
	}

	if(extraInfo){
		int transport[4];
		transport[0] = _settings_game.vehicle.max_trains   > 0 ? (100 * counts[0] / _settings_game.vehicle.max_trains) : 0;
		transport[1] = _settings_game.vehicle.max_roadveh  > 0 ? (100 * counts[1] / _settings_game.vehicle.max_roadveh) : 0;
		transport[2] = _settings_game.vehicle.max_ships    > 0 ? (100 * counts[2] / _settings_game.vehicle.max_ships) : 0;
		transport[3] = _settings_game.vehicle.max_aircraft > 0 ? (100 * counts[3] / _settings_game.vehicle.max_aircraft) : 0;
		CV_TeamMessage(MSG_ALLPROFIT, c->index, "iiii", transport[0], transport[1], transport[3], transport[2]);
	}

	return (uint)(100 * (counts[0] + counts[1] + counts[2] + counts[3]) / (_settings_game.vehicle.max_trains + _settings_game.vehicle.max_roadveh + _settings_game.vehicle.max_aircraft + _settings_game.vehicle.max_ships));
}

/* Goal list and Goal functions */
Money CV_CalculateCompanyGoalValue(const Company *c, int goal, int subgoal, Money goal_value)
{
	if (c == NULL) return (Money)0;
	switch (goal) {
		case CV: //1
			return CV_CalculateCompanyValue(c);
		case INCOME: //2
			return CV_Income(c);
		case CARGO: //
			return CV_Cargo(c);
		case CBV: //4
			return CV_CalculateCityBuilderValue(c);
		case CCARGO: //5
			return CV_Ccargo(c);
		case BALANCE: //6
			return CV_balance(c);
		case CARGOMAP: //7
			return CV_CargoMapPercent(c);
		case TRAINSWITHINCOME: //8
			return (Money)CV_TrainWithIncome(c, (Money)subgoal);
		case FOUNDTOWN: //9
			return (Money)c->founded_town_count;
		case BUSESWITHINCOME: //10
			return (Money)CV_BusWithIncome(c, (Money)subgoal);
		case TOTALINCOME:
			return CV_TotalIncome(c);
		case TRAIN1BUS1: //12
			return (Money)min(CV_BusWithIncome(c, (Money)1), CV_TrainWithIncome(c, (Money)1));
		case RATING: //13
			return CV_Rating(c);
		case FAC: //14
			return CV_Fac(c);
		case RAW: //15
			return CV_Raw(c);
		case SUB: //16
			return CV_Sub(c);
		case CARGOINCOME: //17
			return CV_CargoAmountIncome(c, subgoal);
		case LOAN: //20
			return CV_LoanInOneYear(c);
		case AIR: //21
			return CV_IncomeAir(c);
		case CITYBUILDER: //22
		case CITYBUILDERGS: //23
			return CV_CityBuilder(c);
		case TREES: //24
			return CV_Trees(c);
		case ALLINCOME: //29
			return CV_AllIncome(c, false, goal_value);
		case STEAMINCOME: //30
			return c->income_steam;
		case DIESELINCOME: //31
			return c->income_diesel;
		case BALANCEYEAR: //32
			return CV_BalanceInOneYear(c, subgoal);
		case TRAININCOMERCFACTOR: //33
			return (Money)CV_TrainWithIncomeXRC(c, subgoal, 3);
		case ALLCARGO: //34
			return CV_AllCargo(c, false, goal_value);
		case AIRCRASH: //35
			return (Money)c->crashed_planes;
		case TRAINCRASH: //36
			return (Money)c->crashed_trains;
		case ROADCRASH: //37
			return (Money)c->crashed_rvs;
		case DESERTHERO: //38
			return CV_DesertHero(c);
		case TURNOVERTRAIN: //39
			return CV_AnnualTurnoverTrain(c);
		case TURNOVERROAD: //40
			return CV_AnnualTurnoverRoad(c);
		case TURNOVERSHIP: //41
			return CV_AnnualTurnoverShip(c);
		case TURNOVERAIR: //42
			return CV_AnnualTurnoverAir(c);
		case TURNOVERNOTRAIN: //43
			return (c->train_count == 0) ? (CV_AnnualTurnoverRoad(c) + CV_AnnualTurnoverShip(c) + CV_AnnualTurnoverAir(c)) : (Money)0;
		case TWOSTATIONSTURNOVER: //44
			return (c->station_count <= 2) ? CV_Income(c) : (Money)0;
		case TOURISTSGOODSFOODECS: //48
			return CV_TouristsGoodsFoodECS(c);
		case CARGOT: //49
			return CV_CargoTownAmount(c, subgoal);
		case CARGOQ: //50
			return CV_CargoAmount(c, subgoal);
		case CARGOI: //51
			return CV_CargoIncome(c, subgoal);
		case CARGOIQVALUABLES: //52
			return CV_CargoAIValuables(c, subgoal);
		case INDUSTRY: //53
			return CV_Industry(c, subgoal, -1);
		case TOURISTCENTRE: //54
			return CV_Industry(c, 2, subgoal);
		case STATIONCARGO: //55
			return CV_StationCargo(c, subgoal);
		case DOUBLEINCOME: //56
			return CV_DoubleIncomeYears(c);
		case ALLWITHINCOME: //63
			return (Money)CV_AllWithIncome(c, false);
		default:
			return (Money)0;
	}
}
