/* $Id$ */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <http://www.gnu.org/licenses/>.
 */

/** @file script_townlist.cpp Implementation of ScriptTownList and friends. */

#include "../../stdafx.h"
#include "script_townlist.hpp"
#include "../../town.h"

#include "../../safeguards.h"

#include "script_town.hpp"
#include "script_cargo.hpp"
#include "../../network/luuk_cb.h"
#include "../../company_base.h"

ScriptTownList::ScriptTownList()
{
	Town *t;
	FOR_ALL_TOWNS(t) {
		this->AddItem(t->index);
	}
}

ScriptTownEffectList::ScriptTownEffectList()
{
	for (int i = TE_BEGIN; i < TE_END; i++) {
		this->AddItem(i);
	}
}

/* PCB ADDON FOR GOAL GUI */
ScriptTownCargoReq::ScriptTownCargoReq(TownID town_id)
{
	if(town_id == 0xFFFF - 1){
		uint8 k = 0;
		Company *c;
		FOR_ALL_COMPANIES(c){
			this->AddItem(k++, c->index);
			this->AddItem(k++, c->goal_value_current);
		}
		return;
	}

	Town *t = ::Town::GetIfValid(town_id);
	if(t->owner_company == NULL) return;

	int nextcargo = CB_GetTownNextCargo(t->cache.population);
	uint8 k = 0;
	this->AddItem(k++, t->growtype);
	this->AddItem(k++, nextcargo);
	this->AddItem(k++, (int)CB_GetCargoReqFrom((uint8)nextcargo));

	for(uint8 i = 0; i < NUM_CARGO; i++){
		if (!ScriptCargo::IsValidCargo(i)) continue;
		int req = CB_GetTownReqAmount(t->cache.population, i);
		if(req == 0) continue;
		this->AddItem(k++, i);
		this->AddItem(k++, t->storage[i]);
		this->AddItem(k++, t->act_cargo[i]);
		this->AddItem(k++, req);
	}
}
