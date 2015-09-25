#ifndef LUUK_CB_H
#define LUUK_CB_H

#include "../stdafx.h"
#include "../cargo_type.h"  //CargoID
#include "../town.h"		//Town
#include "network_type.h"	//DestType
#include "../tile_type.h"	//TileIndex
#include "network_internal.h"
#include "../company_base.h"

void CB_SetTownDemands(CargoID cargo, uint amount, uint population, uint decay); //luuk_db.cpp
void CB_ResetTownRequirements(); //luuk_db.cpp
void CB_SortCargoesByFrom(); //luuk_db.cpp
void CB_UpdateDaysThisMonth(Month month); //luuk.cpp

int CB_GetTownNextCargo(uint32 population); //script_townlist.cpp
int CB_GetTownReqAmount(uint32 population, CargoID cargo); //script_townlist.cpp
uint CB_GetCargoReqFrom(CargoID cargo); //script_townlist.cpp, luuk.cpp
uint CB_GetCargoReq(CargoID cargo); //luuk.cpp
uint CB_GetCargoDecay(CargoID cargo); //luuk.cpp

bool CB_ClaimTown(CommandPacket *cp, const NetworkClientInfo *cs); //luuk.cpp
void CB_ResetClaimedTown(Town *t, byte company); //luuk.cpp, luuk_cb.cpp
void CB_PlaceSign(TileIndex tile, const char * text, byte company); //luuk.cpp
void CB_RemoveSign(unsigned int signID, byte company); //luuk.cpp
void CB_RenameSign(int signID, const char * text, byte company); //luuk_cb.cpp
void CB_UpdateTownStrings(); //luuk.cpp
void CB_PrepareMap(); //openttd.cpp
void CB_SendCityGrowthInfo(DestType destType, int dest, byte companyID); //luuk.cpp
void CB_UpdateTownStorage(Town *t); //town_cmd.cpp
void CB_CheckCityGrowth(); //luuk.cpp
void CB_TownReqSomethingMsg(Town *t); //town_cmd.cpp
void CB_Hint(int from_id); //luuk.cpp

#endif /* LUUK_CB */
