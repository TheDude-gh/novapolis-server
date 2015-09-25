#ifndef LUUK_GOAL_H
#define LUUK_GOAL_H

#include "../stdafx.h"
#include "../company_type.h"	//Company
#include "../economy_type.h"	//Money
#include "network_type.h"	//DestType

enum CV_GoalType {
	NOGOAL = 0, // goal types - DONT DELETE ANYTHING!
	CV = 1,
	INCOME = 2,
	CARGO = 3,
	CBV = 4,
	CCARGO = 5,
	BALANCE = 6,
	CARGOMAP = 7,
	TRAINSWITHINCOME = 8,
	FOUNDTOWN = 9,
	BUSESWITHINCOME = 10,
	TOTALINCOME = 11,
	TRAIN1BUS1 = 12,
	RATING = 13,
	FAC = 14,
	RAW = 15,
	SUB = 16,
	CARGOINCOME = 17,
	OIL = 18, //removed
	MAIL = 19, //removed
	LOAN = 20,
	AIR = 21,
	CITYBUILDER = 22,
	CITYBUILDERGS = 23, //GS version
	TREES = 24,
	LOANTREE = 25, //removed
	TREE = 26, //removed
	AIRSPEED = 27,	//removed
	TRAINSPEED = 28, //removed
	ALLINCOME = 29,
	STEAMINCOME = 30,
	DIESELINCOME = 31,
	BALANCEYEAR = 32,
	TRAININCOMERCFACTOR = 33,
	ALLCARGO = 34,
	AIRCRASH = 35,
	TRAINCRASH = 36,
	ROADCRASH = 37,
	DESERTHERO = 38,
	TURNOVERTRAIN = 39,
	TURNOVERROAD = 40,
	TURNOVERSHIP = 41,
	TURNOVERAIR = 42,
	TURNOVERNOTRAIN = 43,
	TWOSTATIONSTURNOVER = 44,
	TERRAFORM = 45, //removed
	AVGSPEED = 46, //removed
	AVGSPEEDTURNOVER = 47, //removed
	TOURISTSGOODSFOODECS = 48,
	CARGOT = 49,
	CARGOQ = 50,
	CARGOI = 51,
	CARGOIQVALUABLES = 52,
	INDUSTRY = 53,
	TOURISTCENTRE = 54,
	STATIONCARGO = 55,
	DOUBLEINCOME = 56,
	TWO1X7STATIONS = 57, //removed
	TWO1X7STATIONSIN2YEARS = 58, //removed
	NEGATIVEPROFITQUARTERS = 59, //removed
	TUNNELMAXCOST = 60,	//removed
	TURNOVERABOVESNOW = 61, //removed
	TURNOVERUNDERSNOW = 62, //removed
	ALLWITHINCOME = 63,
};

void CV_SendScore(DestType desttype, int dest, int goal, int subgoal);	//luuk.cpp
void CV_CheckScores();	//luuk.cpp
void CV_Goal_Message(int from_id);	//luuk.cpp
Money CV_CalculateCompanyGoalValue(const Company *c, int goal, int subgoal = -1, Money goal_value = 0);	//luuk.cpp
Money CV_AnnualIncome(const Company *c, uint year); //luuk.cpp
void CV_Check_Double_Income_Years(Company *c, Money first_year_income); //luuk.cpp, luuk_db.cpp
uint CV_AllWithIncome(const Company* c, bool extraInfo = true); //luuk.cpp
Money CV_AllCargo(const Company *c, bool extraInfo = true, Money goal_value = 0); //luuk.cpp
Money CV_AllIncome(const Company *c, bool extraInfo = true, Money goal_value = 0); //luuk.cpp
#endif

