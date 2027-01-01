/*
* CustomPack - Safe consolidated features from BeachMenu157 + RaiDougie-1.57
* Excludes crash/map-glitch vectors: mprotect 60FPS patch, Tsunami/RemoveWater,
* Preload Everything, and auto-saved IPL flags.
*/
#pragma once

namespace sub
{
	namespace CustomPack_catind
	{
		void Tick();

		void Sub_Main();
		void Sub_MoneyUnlocks();
		void Sub_WorldMaps();
		void Sub_VehicleStunts();
		void Sub_SpecialGuns();
		void Sub_PlayerExtras();
		void Sub_BeachCustomCars();
		void Sub_BeachFunVehicles();
		void Sub_HandlingAndDoors();
	}
}
