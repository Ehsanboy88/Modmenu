/*
* CustomPack - Safe consolidated features from BeachMenu157 + RaiDougie-1.57
*
* Intentionally excluded for PS4 1.57 stability:
*   - Direct 60 FPS / FlipRate mprotect binary patch (use GoldHEN cheat/patch)
*   - Tsunami / RemoveWater / ModifyWater (causes half-water/street glitches)
*   - Preload Everything / auto-saved IPLs in .ini (causes streaming RAM exhaustion)
*/
#include "CustomPack.h"

#include "../macros.h"
#include "../Menu/Menu.h"
#include "../Natives/natives2.h"
#include "../Scripting/GTAentity.h"
#include "../Scripting/GTAped.h"
#include "../Scripting/GTAvehicle.h"
#include "../Scripting/Game.h"
#include "../Scripting/Model.h"
#include "../Scripting/enums.h"
#include "../Submenus/Spooner/SpoonerMode.h"
#include "../Submenus/Teleport/TeleMethods.h"
#include "../Util/GTAmath.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace sub
{
	namespace CustomPack_catind
	{
		// Safe runtime toggles (never auto-saved to .ini so map/game always boots clean)
		static bool s_autoClearArea = false;
		static bool s_backFlipR3 = false;
		static bool s_frontFlipR3 = false;
		static bool s_sideFlipR3 = false;
		static bool s_vehSuperJumpR3 = false;
		static bool s_autoFixWash = false;
		static int  s_torqueMultIdx = 0; // 0=Off, 1=1.5x, 2=2x, 3=4x, 4=8x, 5=16x, 6=32x
		static const std::vector<std::string> s_torqueLabels{ "Off", "1.5x", "2x", "4x", "8x", "16x", "32x" };
		static const float s_torqueValues[] = { 1.0f, 1.5f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f };

		// Velora + Crystalis Handling / Drift / Doors / Noclip state (all safely reset when disabled)
		static bool s_alwaysDrift = false;
		static int  s_driftSlipIdx = 2; // 0=Off, 1=Low, 2=Medium, 3=Max (valid native range 0..3)
		static const std::vector<std::string> s_driftSlipLabels{ "0 (Stock)", "1 (Low)", "2 (Drift)", "3 (Max)" };
		static int  s_topSpeedIdx = 0;
		static const std::vector<std::string> s_topSpeedLabels{ "Stock", "+25%", "+50%", "+100%", "+200%", "+400%" };
		static const float s_topSpeedValues[] = { 0.0f, 25.0f, 50.0f, 100.0f, 200.0f, 400.0f };
		static int  s_downforceIdx = 0; // 0=Off, 1=Street, 2=Track, 3=Glue
		static const std::vector<std::string> s_downforceLabels{ "Off", "Street", "Track", "Glue" };
		static const float s_downforceValues[] = { 0.0f, 1.2f, 2.5f, 4.5f };
		static bool s_vehZeroGrav = false;
		static bool s_autoUnlockNearby = false;
		static Vehicle s_lastDriftVeh = 0;
		static Vehicle s_lastZeroGravVeh = 0;
		static Vehicle s_lastTopSpeedVeh = 0;
		static uint32_t s_lastUnlockTick = 0;

		static bool   s_noclip = false;
		static int    s_noclipSpeedIdx = 1;
		static const std::vector<std::string> s_noclipSpeedLabels{ "Slow (12)", "Normal (32)", "Fast (75)", "Hyper (170)" };
		static const float s_noclipSpeeds[] = { 12.0f, 32.0f, 75.0f, 170.0f };
		static Entity s_noclipEntity = 0;
		static bool   s_noclipWasOn = false;
		static bool   s_noclipSavedVisible = true;

		static bool s_moneyBullets = false;
		static bool s_forceGun = false;
		static bool s_cloneGun = false;
		static bool s_arrestGun = false;
		static int  s_effectBulletIdx = 0;
		static const std::vector<std::string> s_effectBulletLabels{
			"Off", "Molotov", "Petrol", "Propane", "Snowball",
			"Smoke", "StickyBomb", "Plane Rocket", "Fireworks",
			"Water Hydrant", "Valkyrie"
		};
		// Matches GTA V eExplosionTag values
		static const int s_effectBulletExp[] = {
			-1, 3, 9, 10, 39, 20, 2, 18, 38, 13, 40
		};

		static bool s_autoTpWaypoint = false;
		static bool s_superSwim = false;
		static bool s_alienMode = false;
		static bool s_cayoLoaded = false;
		static bool s_casinoLoaded = false;

		// Track spawned entities cleanly so we never exhaust pools
		static std::vector<Object> s_spawnedRamps;
		static std::vector<Ped>    s_spawnedClones;
		static std::vector<Entity> s_spawnedFunExtras;
		static uint32_t s_lastClearTick = 0;
		static uint32_t s_lastFixTick = 0;
		static uint32_t s_lastBulletTick = 0;
		static uint32_t s_lastWpTick = 0;
		static uint32_t s_lastR3Tick = 0;
		static Vector3  s_lastAutoWpCoord(0.0f, 0.0f, 0.0f);
		static bool     s_hasLastAutoWp = false;
		static Vehicle  s_lastTorqueVeh = 0;
		static bool     s_swimWasOn = false;
		static bool     s_alienWasOn = false;

		static constexpr uint32_t kControlR3 = 29; // INPUT_SPECIAL_ABILITY_SECONDARY (R3 on PS4)
		static constexpr size_t   kMaxRamps = 16;
		static constexpr size_t   kMaxClones = 10;

		static void SetStatInt(const char* statName, int value)
		{
			STAT_SET_INT(GET_HASH_KEY(statName), value, TRUE);
		}

		static void AddSpCash(int amount, bool setExact)
		{
			static const char* kCashStats[] = { "SP0_TOTAL_CASH", "SP1_TOTAL_CASH", "SP2_TOTAL_CASH" };
			for (const char* s : kCashStats)
			{
				Hash h = GET_HASH_KEY(s);
				int cur = 0;
				if (setExact)
				{
					STAT_SET_INT(h, amount, TRUE);
				}
				else
				{
					STAT_GET_INT(h, &cur, -1);
					int64_t next = static_cast<int64_t>(cur) + static_cast<int64_t>(amount);
					if (next > 2147483640LL) next = 2147483640LL;
					if (next < 0) next = 0;
					STAT_SET_INT(h, static_cast<int>(next), TRUE);
				}
			}
		}

		static void MaxSpStats()
		{
			static const char* kPrefixes[] = { "SP0_", "SP1_", "SP2_" };
			static const char* kSkills[] = {
				"STAMINA", "STRENGTH", "LUNG_CAPACITY", "WHEELIE_ABILITY",
				"FLYING_ABILITY", "SHOOTING_ABILITY", "STEALTH_ABILITY",
				"DRIVING_ABILITY", "SPECIAL_ABILITY_UNLOCKED"
			};
			for (const char* p : kPrefixes)
			{
				for (const char* k : kSkills)
				{
					std::string stat = std::string(p) + k;
					SetStatInt(stat.c_str(), 100);
				}
			}
		}

		static void GiveAllWeaponsAndMaxAmmo()
		{
			Ped ped = PLAYER_PED_ID();
			if (!DOES_ENTITY_EXIST(ped)) return;
			static const char* kWeapons[] = {
				"WEAPON_KNIFE", "WEAPON_NIGHTSTICK", "WEAPON_HAMMER", "WEAPON_BAT", "WEAPON_CROWBAR",
				"WEAPON_GOLFCLUB", "WEAPON_BOTTLE", "WEAPON_DAGGER", "WEAPON_HATCHET", "WEAPON_MACHETE",
				"WEAPON_FLASHLIGHT", "WEAPON_SWITCHBLADE", "WEAPON_KNUCKLE", "WEAPON_BATTLEAXE",
				"WEAPON_PISTOL", "WEAPON_PISTOL_MK2", "WEAPON_COMBATPISTOL", "WEAPON_APPISTOL",
				"WEAPON_PISTOL50", "WEAPON_SNSPISTOL", "WEAPON_HEAVYPISTOL", "WEAPON_VINTAGEPISTOL",
				"WEAPON_FLAREGUN", "WEAPON_MARKSMANPISTOL", "WEAPON_REVOLVER", "WEAPON_DOUBLEACTION",
				"WEAPON_STUNGUN", "WEAPON_CERAMICPISTOL", "WEAPON_NAVYREVOLVER", "WEAPON_RAYPISTOL",
				"WEAPON_MICROSMG", "WEAPON_SMG", "WEAPON_SMG_MK2", "WEAPON_ASSAULTSMG",
				"WEAPON_COMBATPDW", "WEAPON_MACHINEPISTOL", "WEAPON_MINISMG", "WEAPON_RAYCARBINE",
				"WEAPON_PUMPSHOTGUN", "WEAPON_PUMPSHOTGUN_MK2", "WEAPON_SAWNOFFSHOTGUN",
				"WEAPON_ASSAULTSHOTGUN", "WEAPON_BULLPUPSHOTGUN", "WEAPON_MUSKET",
				"WEAPON_HEAVYSHOTGUN", "WEAPON_DBSHOTGUN", "WEAPON_AUTOSHOTGUN",
				"WEAPON_ASSAULTRIFLE", "WEAPON_ASSAULTRIFLE_MK2", "WEAPON_CARBINERIFLE",
				"WEAPON_CARBINERIFLE_MK2", "WEAPON_ADVANCEDRIFLE", "WEAPON_SPECIALCARBINE",
				"WEAPON_SPECIALCARBINE_MK2", "WEAPON_BULLPUPRIFLE", "WEAPON_BULLPUPRIFLE_MK2",
				"WEAPON_COMPACTRIFLE", "WEAPON_MILITARYRIFLE",
				"WEAPON_MG", "WEAPON_COMBATMG", "WEAPON_COMBATMG_MK2", "WEAPON_GUSENBERG",
				"WEAPON_SNIPERRIFLE", "WEAPON_HEAVYSNIPER", "WEAPON_HEAVYSNIPER_MK2",
				"WEAPON_MARKSMANRIFLE", "WEAPON_MARKSMANRIFLE_MK2",
				"WEAPON_RPG", "WEAPON_GRENADELAUNCHER", "WEAPON_MINIGUN", "WEAPON_FIREWORK",
				"WEAPON_RAILGUN", "WEAPON_HOMINGLAUNCHER", "WEAPON_COMPACTLAUNCHER", "WEAPON_RAYMINIGUN",
				"WEAPON_GRENADE", "WEAPON_BZGAS", "WEAPON_MOLOTOV", "WEAPON_STICKYBOMB",
				"WEAPON_PROXMINE", "WEAPON_SNOWBALL", "WEAPON_PIPEBOMB", "WEAPON_BALL",
				"WEAPON_SMOKEGRENADE", "WEAPON_FLARE", "WEAPON_PETROLCAN", "GADGET_PARACHUTE"
			};
			for (const char* w : kWeapons)
			{
				Hash h = GET_HASH_KEY(w);
				GIVE_WEAPON_TO_PED(ped, h, 9999, FALSE, FALSE);
				SET_PED_AMMO(ped, h, 9999, FALSE);
			}
		}

		static void UnlockAllClothesStats()
		{
			static const char* kChars[] = { "MP0_", "MP1_" };
			for (const char* c : kChars)
			{
				for (int i = 1; i <= 13; i++)
				{
					std::string s = std::string(c) + "ADMIN_CLOTHES_GV_BS_" + std::to_string(i);
					SetStatInt(s.c_str(), -1);
				}
				static const char* kClths[] = {
					"CLTHS_ACQUIRED_BERD", "CLTHS_ACQUIRED_FEET", "CLTHS_ACQUIRED_HAIR",
					"CLTHS_ACQUIRED_JBIB", "CLTHS_ACQUIRED_LEGS", "CLTHS_ACQUIRED_OUTFIT",
					"CLTHS_ACQUIRED_PROPS", "CLTHS_ACQUIRED_SPECIAL", "CLTHS_ACQUIRED_SPECIAL2",
					"CLTHS_ACQUIRED_TEETH", "CLTHS_ACQUIRED_TORSO", "CLTHS_ACQUIRED_DECL",
					"CLTHS_AVAILABLE_HAIR", "CLTHS_AVAILABLE_JBIB", "CLTHS_AVAILABLE_LEGS",
					"CLTHS_AVAILABLE_OUTFIT", "CLTHS_AVAILABLE_PROPS", "CLTHS_AVAILABLE_SPECIAL",
					"CLTHS_AVAILABLE_SPECIAL2"
				};
				for (const char* k : kClths)
				{
					SetStatInt((std::string(c) + k).c_str(), -1);
					for (int i = 1; i <= 7; i++)
					{
						SetStatInt((std::string(c) + k + "_" + std::to_string(i)).c_str(), -1);
					}
				}
			}
		}

		static void UnlockCarModsStats()
		{
			static const char* kChars[] = { "MP0_", "MP1_" };
			for (const char* c : kChars)
			{
				for (int i = 1; i <= 7; i++)
					SetStatInt((std::string(c) + "CHAR_FM_CARMOD_" + std::to_string(i) + "_UNLCK").c_str(), -1);
				SetStatInt((std::string(c) + "AWD_FMFULLYMODDEDCAR").c_str(), 1);
				SetStatInt((std::string(c) + "RACES_WON").c_str(), 50);
				SetStatInt((std::string(c) + "NUMBER_TURBO_STARTS_IN_RACE").c_str(), 50);
				SetStatInt((std::string(c) + "NUMBER_SLIPSTREAMS_IN_RACE").c_str(), 100);
			}
		}

		static void UnlockWeaponSkinsStats()
		{
			static const char* kChars[] = { "MP0_", "MP1_" };
			for (const char* c : kChars)
			{
				for (int i = 1; i <= 3; i++)
					SetStatInt((std::string(c) + "ADMIN_WEAPON_GV_BS_" + std::to_string(i)).c_str(), -1);
				for (int i = 1; i <= 5; i++)
					SetStatInt((std::string(c) + "CHAR_FM_WEAP_ADDON_" + std::to_string(i) + "_UNLCK").c_str(), -1);
				SetStatInt((std::string(c) + "CHAR_FM_WEAP_UNLOCKED").c_str(), -1);
				SetStatInt((std::string(c) + "CHAR_FM_WEAP_UNLOCKED2").c_str(), -1);
				SetStatInt((std::string(c) + "CHAR_WEAP_FM_PURCHASE").c_str(), -1);
				SetStatInt((std::string(c) + "CHAR_WEAP_FM_PURCHASE2").c_str(), -1);
			}
		}

		static void FillArmorAndSnacks()
		{
			Ped ped = PLAYER_PED_ID();
			if (DOES_ENTITY_EXIST(ped))
			{
				SET_ENTITY_HEALTH(ped, GET_ENTITY_MAX_HEALTH(ped), 0);
				SET_PED_ARMOUR(ped, GET_PLAYER_MAX_ARMOUR(PLAYER_ID()));
			}
			static const char* kChars[] = { "MP0_", "MP1_" };
			for (const char* c : kChars)
			{
				SetStatInt((std::string(c) + "NO_BOUGHT_YUM_SNACKS").c_str(), 30);
				SetStatInt((std::string(c) + "NO_BOUGHT_HEALTH_SNACKS").c_str(), 15);
				SetStatInt((std::string(c) + "NO_BOUGHT_EPIC_SNACKS").c_str(), 5);
				for (int i = 1; i <= 5; i++)
					SetStatInt((std::string(c) + "MP_CHAR_ARMOUR_" + std::to_string(i) + "_COUNT").c_str(), 10);
			}
		}

		static void BypassCasinoCooldown()
		{
			// Story + Casino / Lucky Wheel / Chip Limit / Appearance cooldown stats (safe int writes)
			SetStatInt("MPPLY_CASINO_BAN_TIME", 0);
			SetStatInt("MP0_H3_COOLDOWN", 0);
			SetStatInt("MP1_H3_COOLDOWN", 0);
			SetStatInt("MPPLY_LUCKY_WHEEL_USAGE", 0);
			SetStatInt("MP0_LUCKY_WHEEL_USAGE", 0);
			SetStatInt("MP1_LUCKY_WHEEL_USAGE", 0);
			SetStatInt("MPPLY_CASINO_CHIPS_WON_GD", 0);
			SetStatInt("MPPLY_CASINO_CHIPS_WONTIM", 0);
			SetStatInt("MPPLY_CASINO_CHIPS_PUR_GD", 0);
			SetStatInt("MPPLY_CASINO_CHIPS_PURTIM", 0);
			SetStatInt("MP0_ALLOW_GENDER_CHANGE", 52);
			SetStatInt("MP1_ALLOW_GENDER_CHANGE", 52);
		}

		static void UnlockVehicleDoors(Vehicle veh)
		{
			if (!veh || !DOES_ENTITY_EXIST(veh) || !IS_ENTITY_A_VEHICLE(veh)) return;
			SET_VEHICLE_DOORS_LOCKED(veh, 1); // 1 = CARLOCK_UNLOCKED
			SET_VEHICLE_DOORS_LOCKED_FOR_ALL_PLAYERS(veh, FALSE);
			SET_VEHICLE_UNDRIVEABLE(veh, FALSE);
		}

		static void ApplyChromeWheels(Vehicle veh, bool fullChromeBody)
		{
			if (!veh || !DOES_ENTITY_EXIST(veh) || !IS_ENTITY_A_VEHICLE(veh)) return;
			SET_VEHICLE_MOD_KIT(veh, 0);
			int pearl = 0, wheelCol = 0;
			GET_VEHICLE_EXTRA_COLOURS(veh, &pearl, &wheelCol);
			SET_VEHICLE_EXTRA_COLOURS(veh, fullChromeBody ? 0 : pearl, 120); // 120 = Chrome
			if (fullChromeBody)
			{
				SET_VEHICLE_COLOURS(veh, 120, 120);
			}
			SET_VEHICLE_TYRES_CAN_BURST(veh, FALSE);
		}

		static void ResetHandlingOnVeh(Vehicle veh)
		{
			if (!veh || !DOES_ENTITY_EXIST(veh) || !IS_ENTITY_A_VEHICLE(veh)) return;
			SET_VEHICLE_CHEAT_POWER_INCREASE(veh, 1.0f);
			MODIFY_VEHICLE_TOP_SPEED(veh, 0.0f);
			SET_VEHICLE_MAX_SPEED(veh, 0.0f);
			SET_VEHICLE_REDUCE_GRIP(veh, FALSE);
			SET_VEHICLE_REDUCE_GRIP_LEVEL(veh, 0);
			SET_VEHICLE_GRAVITY(veh, TRUE);
		}

		static void RestoreNoclipEntity()
		{
			if (s_noclipEntity != 0 && DOES_ENTITY_EXIST(s_noclipEntity))
			{
				FREEZE_ENTITY_POSITION(s_noclipEntity, FALSE);
				SET_ENTITY_COLLISION(s_noclipEntity, TRUE, TRUE);
				if (IS_ENTITY_A_PED(s_noclipEntity))
					SET_PED_CAN_RAGDOLL(s_noclipEntity, TRUE);
				if (!s_noclipSavedVisible)
					SET_ENTITY_VISIBLE(s_noclipEntity, FALSE, FALSE);
			}
			Ped ped = PLAYER_PED_ID();
			if (DOES_ENTITY_EXIST(ped))
			{
				FREEZE_ENTITY_POSITION(ped, FALSE);
				SET_ENTITY_COLLISION(ped, TRUE, TRUE);
				SET_PED_CAN_RAGDOLL(ped, TRUE);
			}
			s_noclipEntity = 0;
			s_noclipWasOn = false;
			s_noclipSavedVisible = true;
		}

		static void ClearAreaAroundPlayer(float radius)
		{
			Ped ped = PLAYER_PED_ID();
			if (!DOES_ENTITY_EXIST(ped)) return;
			Vector3 pos = GET_ENTITY_COORDS(ped, TRUE);
			CLEAR_AREA_OF_VEHICLES(pos.x, pos.y, pos.z, radius, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE, 0);
			CLEAR_AREA_OF_PEDS(pos.x, pos.y, pos.z, radius, 1);
			CLEAR_AREA_OF_OBJECTS(pos.x, pos.y, pos.z, radius, 0);
			CLEAR_AREA_OF_PROJECTILES(pos.x, pos.y, pos.z, radius, 0);
		}

		static void LoadCayoPerico(bool load)
		{
			SET_ISLAND_ENABLED("HeistIsland", load ? TRUE : FALSE);
			s_cayoLoaded = load;
			if (load)
			{
				teleport_net_ped(Game::PlayerPed(), 4840.571f, -5174.425f, 2.0f);
				Game::Print::PrintBottomCentre("Cayo Perico ~g~Loaded~s~ (on-demand).");
			}
			else
			{
				Game::Print::PrintBottomCentre("Cayo Perico ~y~Unloaded~s~.");
			}
		}

		static void LoadCasinoIpls(bool load)
		{
			static const char* kIpls[] = {
				"vw_casino_main",
				"vw_casino_garage",
				"vw_casino_carpark",
				"vw_casino_penthouse",
				"hei_dlc_windows_casino",
				"hei_dlc_casino_aircon",
				"vw_dlc_casino_door",
				"hei_dlc_casino_door",
				"ch_int_placement_ch_interior_1_dlc_casino_heist_milo_"
			};
			for (const char* ipl : kIpls)
			{
				if (load) REQUEST_IPL(ipl);
				else REMOVE_IPL(ipl);
			}
			s_casinoLoaded = load;
			Game::Print::PrintBottomCentre(load ? "Diamond Casino IPLs ~g~Loaded~s~." : "Diamond Casino IPLs ~y~Unloaded~s~.");
		}

		static void SpawnRampAt(const Vector3& pos, float heading)
		{
			Hash hash = GET_HASH_KEY("stt_prop_ramp_jump_xxl");
			if (!IS_MODEL_IN_CDIMAGE(hash))
				hash = GET_HASH_KEY("prop_mp_ramp_03");
			if (!IS_MODEL_IN_CDIMAGE(hash))
			{
				Game::Print::PrintBottomCentre("~r~Ramp model not found.");
				return;
			}
			REQUEST_MODEL(hash);
			for (int i = 0; i < 60 && !HAS_MODEL_LOADED(hash); i++) WAIT(10);
			if (!HAS_MODEL_LOADED(hash)) return;

			if (s_spawnedRamps.size() >= kMaxRamps)
			{
				Object old = s_spawnedRamps.front();
				if (DOES_ENTITY_EXIST(old)) DELETE_OBJECT(&old);
				s_spawnedRamps.erase(s_spawnedRamps.begin());
			}
			Object obj = CREATE_OBJECT(hash, pos.x, pos.y, pos.z, FALSE, FALSE, FALSE);
			if (DOES_ENTITY_EXIST(obj))
			{
				SET_ENTITY_HEADING(obj, heading);
				FREEZE_ENTITY_POSITION(obj, TRUE);
				SET_ENTITY_LOD_DIST(obj, 1000);
				s_spawnedRamps.push_back(obj);
				Game::Print::PrintBottomCentre("Stunt Ramp ~g~Spawned~s~ (" + std::to_string(s_spawnedRamps.size()) + ")");
			}
			SET_MODEL_AS_NO_LONGER_NEEDED(hash);
		}

		static void DeleteSpawnedRampsAndClones()
		{
			int r = 0, c = 0;
			for (Object o : s_spawnedRamps)
			{
				if (DOES_ENTITY_EXIST(o)) { DELETE_OBJECT(&o); r++; }
			}
			s_spawnedRamps.clear();
			for (Ped p : s_spawnedClones)
			{
				if (DOES_ENTITY_EXIST(p)) { DELETE_PED(&p); c++; }
			}
			s_spawnedClones.clear();
			int f = 0;
			for (Entity e : s_spawnedFunExtras)
			{
				if (DOES_ENTITY_EXIST(e)) { DETACH_ENTITY(e, TRUE, TRUE); SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE); DELETE_ENTITY(&e); f++; }
			}
			s_spawnedFunExtras.clear();
			Game::Print::PrintBottomCentre("Deleted ~g~" + std::to_string(r) + "~s~ ramps, ~g~" + std::to_string(c) + "~s~ clones & ~g~" + std::to_string(f) + "~s~ fun props.");
		}

		static Vector3 CamForwardDir()
		{
			Vector3 rot = GET_GAMEPLAY_CAM_ROT(2);
			float rx = rot.x * 0.0174532924f;
			float rz = rot.z * 0.0174532924f;
			float cosX = std::fabs(std::cos(rx));
			return Vector3(-std::sin(rz) * cosX, std::cos(rz) * cosX, std::sin(rx));
		}

		static void ApplyVehFlip(int mode) // 0=back, 1=front, 2=side, 3=jump
		{
			Ped ped = PLAYER_PED_ID();
			if (!IS_PED_IN_ANY_VEHICLE(ped, FALSE)) return;
			Vehicle veh = GET_VEHICLE_PED_IS_IN(ped, FALSE);
			if (!DOES_ENTITY_EXIST(veh)) return;
			if (mode == 3)
			{
				APPLY_FORCE_TO_ENTITY(veh, 1, 0.0f, 0.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0, FALSE, TRUE, TRUE, FALSE, TRUE);
			}
			else if (mode == 0)
			{
				APPLY_FORCE_TO_ENTITY(veh, 1, 0.0f, 0.0f, 9.5f, 0.0f, 0.0f, 0.0f, 0, FALSE, TRUE, TRUE, FALSE, TRUE);
				APPLY_FORCE_TO_ENTITY(veh, 1, 0.0f, 0.0f, -6.5f, 0.0f, -2.5f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
			}
			else if (mode == 1)
			{
				APPLY_FORCE_TO_ENTITY(veh, 1, 0.0f, 0.0f, 9.5f, 0.0f, 0.0f, 0.0f, 0, FALSE, TRUE, TRUE, FALSE, TRUE);
				APPLY_FORCE_TO_ENTITY(veh, 1, 0.0f, 0.0f, -6.5f, 0.0f, 2.5f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
			}
			else if (mode == 2)
			{
				APPLY_FORCE_TO_ENTITY(veh, 1, 0.0f, 0.0f, 9.5f, 0.0f, 0.0f, 0.0f, 0, FALSE, TRUE, TRUE, FALSE, TRUE);
				APPLY_FORCE_TO_ENTITY(veh, 1, 0.0f, 0.0f, -6.5f, 2.0f, 0.0f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
			}
		}

		void Tick()
		{
			Ped ped = PLAYER_PED_ID();
			if (!DOES_ENTITY_EXIST(ped)) return;
			Player player = PLAYER_ID();
			uint32_t now = GetTickCount();

			// 1. Auto Clear Area (throttled 1.5s)
			if (s_autoClearArea && now >= s_lastClearTick + 1500U)
			{
				ClearAreaAroundPlayer(50.0f);
				s_lastClearTick = now;
			}

			// 2. Super / Fast Swim (safe restore when disabled)
			if (s_superSwim)
			{
				SET_SWIM_MULTIPLIER_FOR_PLAYER(player, 1.49f);
				s_swimWasOn = true;
			}
			else if (s_swimWasOn)
			{
				SET_SWIM_MULTIPLIER_FOR_PLAYER(player, 1.0f);
				s_swimWasOn = false;
			}

			// 3. Alien Mode (low gravity, safe restore when disabled)
			if (s_alienMode)
			{
				SET_GRAVITY_LEVEL(2);
				s_alienWasOn = true;
			}
			else if (s_alienWasOn)
			{
				SET_GRAVITY_LEVEL(0);
				s_alienWasOn = false;
			}

			// 4. Vehicle stunts, handling, drift, downforce & auto-unlock
			Vehicle curVeh = 0;
			if (IS_PED_IN_ANY_VEHICLE(ped, FALSE))
			{
				Vehicle v = GET_VEHICLE_PED_IS_IN(ped, FALSE);
				if (DOES_ENTITY_EXIST(v) && IS_ENTITY_A_VEHICLE(v))
					curVeh = v;
			}

			// Safely restore previous vehicle whenever player exits or switches cars
			if (s_lastTorqueVeh != 0 && (s_lastTorqueVeh != curVeh || s_torqueMultIdx == 0))
			{
				if (DOES_ENTITY_EXIST(s_lastTorqueVeh) && IS_ENTITY_A_VEHICLE(s_lastTorqueVeh))
					SET_VEHICLE_CHEAT_POWER_INCREASE(s_lastTorqueVeh, 1.0f);
				s_lastTorqueVeh = 0;
			}
			if (s_lastTopSpeedVeh != 0 && (s_lastTopSpeedVeh != curVeh || s_topSpeedIdx == 0))
			{
				if (DOES_ENTITY_EXIST(s_lastTopSpeedVeh) && IS_ENTITY_A_VEHICLE(s_lastTopSpeedVeh))
				{
					MODIFY_VEHICLE_TOP_SPEED(s_lastTopSpeedVeh, 0.0f);
					SET_VEHICLE_MAX_SPEED(s_lastTopSpeedVeh, 0.0f);
				}
				s_lastTopSpeedVeh = 0;
			}
			if (s_lastDriftVeh != 0 && (s_lastDriftVeh != curVeh || !s_alwaysDrift))
			{
				if (DOES_ENTITY_EXIST(s_lastDriftVeh) && IS_ENTITY_A_VEHICLE(s_lastDriftVeh))
				{
					SET_VEHICLE_REDUCE_GRIP(s_lastDriftVeh, FALSE);
					SET_VEHICLE_REDUCE_GRIP_LEVEL(s_lastDriftVeh, 0);
				}
				s_lastDriftVeh = 0;
			}
			if (s_lastZeroGravVeh != 0 && (s_lastZeroGravVeh != curVeh || !s_vehZeroGrav))
			{
				if (DOES_ENTITY_EXIST(s_lastZeroGravVeh) && IS_ENTITY_A_VEHICLE(s_lastZeroGravVeh))
					SET_VEHICLE_GRAVITY(s_lastZeroGravVeh, TRUE);
				s_lastZeroGravVeh = 0;
			}

			if (curVeh != 0)
			{
				if (s_autoFixWash && now >= s_lastFixTick + 600U)
				{
					SET_VEHICLE_FIXED(curVeh);
					SET_VEHICLE_DIRT_LEVEL(curVeh, 0.0f);
					s_lastFixTick = now;
				}

				if (s_torqueMultIdx > 0 && s_torqueMultIdx < static_cast<int>(sizeof(s_torqueValues) / sizeof(s_torqueValues[0])))
				{
					SET_VEHICLE_CHEAT_POWER_INCREASE(curVeh, s_torqueValues[s_torqueMultIdx]);
					s_lastTorqueVeh = curVeh;
				}

				if (s_topSpeedIdx > 0 && s_topSpeedIdx < static_cast<int>(sizeof(s_topSpeedValues) / sizeof(s_topSpeedValues[0])))
				{
					MODIFY_VEHICLE_TOP_SPEED(curVeh, s_topSpeedValues[s_topSpeedIdx]);
					SET_VEHICLE_MAX_SPEED(curVeh, 0.0f);
					s_lastTopSpeedVeh = curVeh;
				}

				if (s_alwaysDrift)
				{
					int lvl = (s_driftSlipIdx < 0) ? 0 : (s_driftSlipIdx > 3 ? 3 : s_driftSlipIdx);
					SET_VEHICLE_REDUCE_GRIP(curVeh, lvl > 0 ? TRUE : FALSE);
					SET_VEHICLE_REDUCE_GRIP_LEVEL(curVeh, lvl);
					s_lastDriftVeh = curVeh;
				}

				if (s_vehZeroGrav)
				{
					SET_VEHICLE_GRAVITY(curVeh, FALSE);
					s_lastZeroGravVeh = curVeh;
				}

				if (s_downforceIdx > 0 && !s_noclip && !s_vehZeroGrav &&
					s_downforceIdx < static_cast<int>(sizeof(s_downforceValues) / sizeof(s_downforceValues[0])))
				{
					float spd = GET_ENTITY_SPEED(curVeh);
					if (spd > 6.0f && IS_VEHICLE_ON_ALL_WHEELS(curVeh))
					{
						float factor = s_downforceValues[s_downforceIdx];
						APPLY_FORCE_TO_ENTITY(curVeh, 1, 0.0f, 0.0f, -factor, 0.0f, 0.0f, 0.0f, 0, FALSE, TRUE, TRUE, FALSE, TRUE);
					}
				}

				if ((s_backFlipR3 || s_frontFlipR3 || s_sideFlipR3 || s_vehSuperJumpR3) &&
					!s_noclip && !sub::Spooner::SpoonerMode::bEnabled &&
					Menu::currentsub == SUB::CLOSED &&
					now >= s_lastR3Tick + 350U &&
					(IS_CONTROL_JUST_PRESSED(0, kControlR3) || IS_DISABLED_CONTROL_JUST_PRESSED(0, kControlR3)))
				{
					if (s_vehSuperJumpR3) ApplyVehFlip(3);
					else if (s_backFlipR3) ApplyVehFlip(0);
					else if (s_frontFlipR3) ApplyVehFlip(1);
					else if (s_sideFlipR3) ApplyVehFlip(2);
					s_lastR3Tick = now;
				}
			}

			// 4b. Auto Unlock Nearby Vehicle (throttled 1.2s)
			if (s_autoUnlockNearby && now >= s_lastUnlockTick + 1200U)
			{
				s_lastUnlockTick = now;
				Vector3 p = GET_ENTITY_COORDS(ped, TRUE);
				Vehicle nearVeh = GET_CLOSEST_VEHICLE(p.x, p.y, p.z, 25.0f, 0, 71);
				if (nearVeh != 0 && DOES_ENTITY_EXIST(nearVeh))
					UnlockVehicleDoors(nearVeh);
			}

			// 4c. Smooth Noclip (on foot or inside vehicle; never hijacks menu controls)
			if (s_noclip)
			{
				Entity target = (curVeh != 0) ? static_cast<Entity>(curVeh) : static_cast<Entity>(ped);
				if (s_noclipEntity != target)
				{
					if (s_noclipEntity != 0)
						RestoreNoclipEntity();
					s_noclipEntity = target;
					s_noclipSavedVisible = (IS_ENTITY_VISIBLE(target) != FALSE);
				}
				s_noclipWasOn = true;

				FREEZE_ENTITY_POSITION(target, TRUE);
				SET_ENTITY_COLLISION(target, FALSE, FALSE);
				if (target == ped)
					SET_PED_CAN_RAGDOLL(ped, FALSE);

				// Keep frozen in mid-air while menu or Spooner Mode is open; fly freely otherwise
				if (Menu::currentsub == SUB::CLOSED && !sub::Spooner::SpoonerMode::bEnabled)
				{
					float dt = GET_FRAME_TIME();
					if (dt < 0.001f) dt = 0.016f;
					if (dt > 0.1f) dt = 0.1f;

					int si = (s_noclipSpeedIdx < 0) ? 0 : (s_noclipSpeedIdx > 3 ? 3 : s_noclipSpeedIdx);
					float spd = s_noclipSpeeds[si];
					if (IS_CONTROL_PRESSED(0, INPUT_SPRINT) || IS_DISABLED_CONTROL_PRESSED(0, INPUT_SPRINT))
						spd *= 2.5f;

					// Disable gameplay movement only (group 0) so R1 + D-Pad Left always works
					DISABLE_CONTROL_ACTION(0, INPUT_MOVE_LR, TRUE);
					DISABLE_CONTROL_ACTION(0, INPUT_MOVE_UD, TRUE);
					DISABLE_CONTROL_ACTION(0, INPUT_VEH_ACCELERATE, TRUE);
					DISABLE_CONTROL_ACTION(0, INPUT_VEH_BRAKE, TRUE);

					float moveUD = -GET_DISABLED_CONTROL_NORMAL(0, INPUT_MOVE_UD);
					float moveLR = GET_DISABLED_CONTROL_NORMAL(0, INPUT_MOVE_LR);
					float moveUp = 0.0f;
					if (IS_CONTROL_PRESSED(2, INPUT_FRONTEND_RT) || IS_DISABLED_CONTROL_PRESSED(2, INPUT_FRONTEND_RT)) moveUp += 1.0f;
					if (IS_CONTROL_PRESSED(2, INPUT_FRONTEND_LT) || IS_DISABLED_CONTROL_PRESSED(2, INPUT_FRONTEND_LT)) moveUp -= 1.0f;

					Vector3 camRot = GET_GAMEPLAY_CAM_ROT(2);
					Vector3 fwd = CamForwardDir();
					float rz = camRot.z * 0.0174532924f;
					Vector3 right(std::cos(rz), std::sin(rz), 0.0f);

					Vector3 pos = GET_ENTITY_COORDS(target, TRUE);
					pos.x += (fwd.x * moveUD + right.x * moveLR) * spd * dt;
					pos.y += (fwd.y * moveUD + right.y * moveLR) * spd * dt;
					pos.z += (fwd.z * moveUD + moveUp) * spd * dt;

					SET_ENTITY_COORDS_NO_OFFSET(target, pos.x, pos.y, pos.z, FALSE, FALSE, FALSE);
					SET_ENTITY_HEADING(target, camRot.z);
				}
			}
			else if (s_noclipWasOn || s_noclipEntity != 0)
			{
				RestoreNoclipEntity();
			}

			// 5. Special Guns & Effect Bullets (throttled so pool cannot overflow)
			if ((s_moneyBullets || s_forceGun || s_cloneGun || s_arrestGun || s_effectBulletIdx > 0) &&
				IS_PED_SHOOTING(ped) && now >= s_lastBulletTick + 180U)
			{
				s_lastBulletTick = now;
				Vector3_t impactRaw{};
				bool hasImpact = GET_PED_LAST_WEAPON_IMPACT_COORD(ped, &impactRaw) != FALSE;

				if (hasImpact && s_moneyBullets)
				{
					CREATE_MONEY_PICKUPS(impactRaw.x, impactRaw.y, impactRaw.z, 2000, 1, 0);
				}

				if (hasImpact && s_effectBulletIdx > 0 && s_effectBulletIdx < static_cast<int>(sizeof(s_effectBulletExp) / sizeof(s_effectBulletExp[0])))
				{
					int expType = s_effectBulletExp[s_effectBulletIdx];
					if (expType >= 0)
						ADD_EXPLOSION(impactRaw.x, impactRaw.y, impactRaw.z, expType, 1.0f, TRUE, FALSE, 0.25f, FALSE);
				}

				if (s_forceGun || s_cloneGun || s_arrestGun)
				{
					Entity aimed = 0;
					if (GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(player, &aimed) && DOES_ENTITY_EXIST(aimed))
					{
						if (s_forceGun)
						{
							Vector3 dir = CamForwardDir();
							APPLY_FORCE_TO_ENTITY(aimed, 1, dir.x * 65.0f, dir.y * 65.0f, dir.z * 65.0f + 12.0f, 0.0f, 0.0f, 0.0f, 0, FALSE, TRUE, TRUE, FALSE, TRUE);
						}
						if (IS_ENTITY_A_PED(aimed) && aimed != ped)
						{
							if (s_arrestGun)
								TASK_HANDS_UP(aimed, 10000, ped, -1, 0);
							if (s_cloneGun)
							{
								if (s_spawnedClones.size() >= kMaxClones)
								{
									Ped old = s_spawnedClones.front();
									if (DOES_ENTITY_EXIST(old)) DELETE_PED(&old);
									s_spawnedClones.erase(s_spawnedClones.begin());
								}
								Ped cloned = CLONE_PED(aimed, FALSE, FALSE, TRUE);
								if (DOES_ENTITY_EXIST(cloned))
									s_spawnedClones.push_back(cloned);
							}
						}
					}
				}
			}

			// 6. Auto Teleport to Waypoint (triggers once per distinct waypoint)
			if (s_autoTpWaypoint && now >= s_lastWpTick + 450U)
			{
				s_lastWpTick = now;
				Blip blip = GET_FIRST_BLIP_INFO_ID(8); // Waypoint
				if (DOES_BLIP_EXIST(blip))
				{
					Vector3 wp = GET_BLIP_INFO_ID_COORD(blip);
					float dx = wp.x - s_lastAutoWpCoord.x;
					float dy = wp.y - s_lastAutoWpCoord.y;
					if (!s_hasLastAutoWp || (dx * dx + dy * dy) > 25.0f)
					{
						s_lastAutoWpCoord = wp;
						s_hasLastAutoWp = true;
						sub::TeleportLocations_catind::TeleMethods::ToWaypoint241();
					}
				}
				else
				{
					s_hasLastAutoWp = false;
				}
			}
		}

		void Sub_Main()
		{
			AddTitle("Custom Pack");
			AddOption("Vehicle Mod (23 Custom Cars)", null, nullFunc, SUB::CUSTOM_PACK_CARS);
			AddOption("Vehicle Fun (10 Beach Specials)", null, nullFunc, SUB::CUSTOM_PACK_FUN);
			AddOption("Saved Vehicles (Save / Load)", null, nullFunc, SUB::VEHICLE_SAVER);
			AddOption("Handling, Drift, Chrome & Doors", null, nullFunc, SUB::CUSTOM_PACK_HANDLING);
			AddOption("All Vehicle Categories (Beach Order)", null, nullFunc, SUB::SPAWNVEHICLE);
			AddOption("Money & Unlocks", null, nullFunc, SUB::CUSTOM_PACK_MONEY);
			AddOption("World, IPLs & Ramps", null, nullFunc, SUB::CUSTOM_PACK_WORLD);
			AddOption("Vehicle Stunts & Torque", null, nullFunc, SUB::CUSTOM_PACK_VEH);
			AddOption("Special Guns & Bullets", null, nullFunc, SUB::CUSTOM_PACK_WEAPONS);
			AddOption("Player & Extras", null, nullFunc, SUB::CUSTOM_PACK_PLAYER);
			AddBreak("--- Safe Defaults ---");
			AddOption("Clear Ramps, Clones & Fun Props", null, DeleteSpawnedRampsAndClones);
		}

		void Sub_MoneyUnlocks()
		{
			bool bAdd1M = false, bAdd10M = false, bAdd100M = false, bSetMax = false, bDrop = false;
			bool bStats = false, bWeapons = false, bClothes = false, bCarMods = false;
			bool bWeapSkins = false, bSnacks = false, bCasino = false, bAll = false;

			AddTitle("Money & Unlocks");
			AddBreak("--- Story Mode Money ---");
			AddOption("Add +$1,000,000 (All 3 Chars)", bAdd1M);
			AddOption("Add +$10,000,000 (All 3 Chars)", bAdd10M);
			AddOption("Add +$100,000,000 (All 3 Chars)", bAdd100M);
			AddOption("Set Max Cash ($2.1B Story)", bSetMax);
			AddOption("Drop $2,000 Cash Pickup", bDrop);
			AddBreak("--- Unlocks ---");
			AddOption("UNLOCK EVERYTHING (One Tap)", bAll);
			AddOption("Give All Weapons & 9999 Ammo", bWeapons);
			AddOption("Max All Story Skills (100%)", bStats);
			AddOption("Unlock All Clothes & Shirts", bClothes);
			AddOption("Unlock All Car Mods (LSC)", bCarMods);
			AddOption("Unlock All Weapon Skins & Addons", bWeapSkins);
			AddOption("Full Health, Armor & Snacks", bSnacks);
			AddOption("Bypass Casino & Appearance Cooldowns", bCasino);

			if (bAdd1M) { AddSpCash(1000000, false); Game::Print::PrintBottomCentre("+$1M added to Story Mode characters."); }
			if (bAdd10M) { AddSpCash(10000000, false); Game::Print::PrintBottomCentre("+$10M added to Story Mode characters."); }
			if (bAdd100M) { AddSpCash(100000000, false); Game::Print::PrintBottomCentre("+$100M added to Story Mode characters."); }
			if (bSetMax) { AddSpCash(2147483640, true); Game::Print::PrintBottomCentre("Story Mode cash set to ~g~$2.1B~s~."); }
			if (bDrop)
			{
				Vector3 p = GET_ENTITY_COORDS(PLAYER_PED_ID(), TRUE);
				CREATE_MONEY_PICKUPS(p.x, p.y, p.z + 0.5f, 2000, 1, 0);
				Game::Print::PrintBottomCentre("Dropped $2,000 pickup.");
			}
			if (bStats) { MaxSpStats(); Game::Print::PrintBottomCentre("Story Mode skills set to ~g~100%~s~."); }
			if (bWeapons) { GiveAllWeaponsAndMaxAmmo(); Game::Print::PrintBottomCentre("All weapons + 9999 ammo ~g~Given~s~."); }
			if (bClothes) { UnlockAllClothesStats(); Game::Print::PrintBottomCentre("All clothes & shirts ~g~Unlocked~s~."); }
			if (bCarMods) { UnlockCarModsStats(); Game::Print::PrintBottomCentre("All LSC car mods ~g~Unlocked~s~."); }
			if (bWeapSkins) { UnlockWeaponSkinsStats(); Game::Print::PrintBottomCentre("All weapon skins & addons ~g~Unlocked~s~."); }
			if (bSnacks) { FillArmorAndSnacks(); Game::Print::PrintBottomCentre("Health, armor & snacks ~g~Refilled~s~."); }
			if (bCasino) { BypassCasinoCooldown(); Game::Print::PrintBottomCentre("Casino, Wheel, Chips & Appearance cooldowns ~g~Cleared~s~."); }
			if (bAll)
			{
				MaxSpStats();
				GiveAllWeaponsAndMaxAmmo();
				UnlockAllClothesStats();
				UnlockCarModsStats();
				UnlockWeaponSkinsStats();
				FillArmorAndSnacks();
				BypassCasinoCooldown();
				Game::Print::PrintBottomCentre("~g~Everything Unlocked!~s~ (Weapons, Clothes, Mods, Stats)");
			}
		}

		void Sub_WorldMaps()
		{
			bool bCayoOn = false, bCayoOff = false, bCasinoOn = false, bCasinoOff = false;
			bool bTpPent = false, bTpChiliad = false, bTpDesertUfo = false, bTpCarrier = false;
			bool bLsiaRamp = false, bAheadRamp = false, bClearNow = false, bDel = false;

			AddTitle("World, IPLs & Ramps");
			AddLocal("Cayo Perico (Load & TP)", s_cayoLoaded, bCayoOn, bCayoOff);
			AddOption("Unload Cayo Perico", bCayoOff);
			AddLocal("Diamond Casino IPLs", s_casinoLoaded, bCasinoOn, bCasinoOff);
			AddOption("Teleport: Casino Penthouse", bTpPent);
			AddOption("Teleport: Mount Chiliad UFO", bTpChiliad);
			AddOption("Teleport: Desert UFO (Hippie)", bTpDesertUfo);
			AddOption("Teleport: Aircraft Carrier", bTpCarrier);
			AddBreak("--- Ramps & Cleanup ---");
			AddOption("Spawn Airport Ramp (LSIA)", bLsiaRamp);
			AddOption("Spawn Stunt Ramp Ahead", bAheadRamp);
			AddOption("Delete Spawned Ramps", bDel);
			AddOption("Clear Area Now (50m)", bClearNow);
			AddToggle("Auto Clear Area (50m)", s_autoClearArea);

			if (bCayoOn) LoadCayoPerico(true);
			if (bCayoOff) LoadCayoPerico(false);
			if (bCasinoOn) LoadCasinoIpls(true);
			if (bCasinoOff) LoadCasinoIpls(false);
			if (bTpPent) { LoadCasinoIpls(true); teleport_net_ped(Game::PlayerPed(), 976.636f, 70.295f, 115.164f); }
			if (bTpChiliad) teleport_net_ped(Game::PlayerPed(), 501.529f, 5593.865f, 796.232f);
			if (bTpDesertUfo) teleport_net_ped(Game::PlayerPed(), 2490.0f, 3777.0f, 2411.0f);
			if (bTpCarrier)
			{
				REQUEST_IPL("hei_carrier");
				REQUEST_IPL("hei_carrier_DistantLights");
				REQUEST_IPL("hei_Carrier_int1");
				REQUEST_IPL("hei_Carrier_int2");
				REQUEST_IPL("hei_Carrier_int3");
				REQUEST_IPL("hei_Carrier_int4");
				REQUEST_IPL("hei_Carrier_int5");
				REQUEST_IPL("hei_Carrier_int6");
				REQUEST_IPL("hei_carrier_LODLights");
				teleport_net_ped(Game::PlayerPed(), 3084.730f, -4770.709f, 15.262f);
			}
			if (bLsiaRamp) SpawnRampAt(Vector3(-1336.0f, -3044.0f, 13.0f), 330.0f);
			if (bAheadRamp)
			{
				Ped ped = PLAYER_PED_ID();
				Entity ref = IS_PED_IN_ANY_VEHICLE(ped, FALSE) ? GET_VEHICLE_PED_IS_IN(ped, FALSE) : ped;
				Vector3 p = GET_ENTITY_COORDS(ref, TRUE);
				Vector3 fwd = GET_ENTITY_FORWARD_VECTOR(ref);
				float hdg = GET_ENTITY_HEADING(ref);
				SpawnRampAt(Vector3(p.x + fwd.x * 16.0f, p.y + fwd.y * 16.0f, p.z - 0.8f), hdg);
			}
			if (bDel) DeleteSpawnedRampsAndClones();
			if (bClearNow) { ClearAreaAroundPlayer(50.0f); Game::Print::PrintBottomCentre("Area ~g~Cleared~s~."); }
		}

		void Sub_VehicleStunts()
		{
			bool bTorquePlus = false, bTorqueMinus = false, bFixNow = false;
			bool bBackNow = false, bFrontNow = false, bSideNow = false, bJumpNow = false;

			AddTitle("Vehicle Stunts & Torque");
			AddOption("Fix & Wash Vehicle Now", bFixNow);
			AddToggle("Auto Fix & Wash", s_autoFixWash);
			AddTexter("Engine Torque Multiplier", s_torqueMultIdx, s_torqueLabels, null, bTorquePlus, bTorqueMinus);
			AddBreak("--- R3 Stunts ---");
			AddToggle("Back Flip (Press R3)", s_backFlipR3);
			AddToggle("Front Flip (Press R3)", s_frontFlipR3);
			AddToggle("Side Flip (Press R3)", s_sideFlipR3);
			AddToggle("Vehicle Super Jump (Press R3)", s_vehSuperJumpR3);
			AddBreak("--- Instant ---");
			AddOption("Do Back Flip Now", bBackNow);
			AddOption("Do Front Flip Now", bFrontNow);
			AddOption("Do Side Flip Now", bSideNow);
			AddOption("Do Super Jump Now", bJumpNow);

			if (bTorquePlus && s_torqueMultIdx < static_cast<int>(s_torqueLabels.size()) - 1) s_torqueMultIdx++;
			if (bTorqueMinus && s_torqueMultIdx > 0) s_torqueMultIdx--;
			if (bFixNow)
			{
				Ped ped = PLAYER_PED_ID();
				if (IS_PED_IN_ANY_VEHICLE(ped, FALSE))
				{
					Vehicle v = GET_VEHICLE_PED_IS_IN(ped, FALSE);
					SET_VEHICLE_FIXED(v);
					SET_VEHICLE_DIRT_LEVEL(v, 0.0f);
					Game::Print::PrintBottomCentre("Vehicle ~g~Fixed & Washed~s~.");
				}
			}
			if (bBackNow) ApplyVehFlip(0);
			if (bFrontNow) ApplyVehFlip(1);
			if (bSideNow) ApplyVehFlip(2);
			if (bJumpNow) ApplyVehFlip(3);
		}

		void Sub_SpecialGuns()
		{
			bool bEffPlus = false, bEffMinus = false, bDel = false;
			AddTitle("Special Guns & Bullets");
			AddToggle("Money Bullets ($2,000)", s_moneyBullets);
			AddToggle("Force Gun (Blast Aimed)", s_forceGun);
			AddToggle("Clone Gun (Ped Aimed)", s_cloneGun);
			AddToggle("Arrest Gun (Hands Up)", s_arrestGun);
			AddTexter("Effect Bullets", s_effectBulletIdx, s_effectBulletLabels, null, bEffPlus, bEffMinus);
			AddOption("Delete Spawned Clones", bDel);

			if (bEffPlus && s_effectBulletIdx < static_cast<int>(s_effectBulletLabels.size()) - 1) s_effectBulletIdx++;
			if (bEffMinus && s_effectBulletIdx > 0) s_effectBulletIdx--;
			if (bDel) DeleteSpawnedRampsAndClones();
		}

		void Sub_PlayerExtras()
		{
			bool bAttack = false, bFill = false, bNcPlus = false, bNcMinus = false;
			AddTitle("Player & Extras");
			AddToggle("Noclip (Close Menu: Stick + R2/L2)", s_noclip);
			AddTexter("Noclip Speed", s_noclipSpeedIdx, s_noclipSpeedLabels, null, bNcPlus, bNcMinus);
			AddBreak("--- Extras ---");
			AddToggle("Auto Teleport To Waypoint", s_autoTpWaypoint);
			AddToggle("Super / Fast Swim (1.49x)", s_superSwim);
			AddToggle("Alien Mode (Low Gravity)", s_alienMode);
			AddOption("Full Health & Armor Now", bFill);
			AddOption("Animal / Ped Attack (Nearest)", bAttack);

			if (bNcPlus && s_noclipSpeedIdx < static_cast<int>(s_noclipSpeedLabels.size()) - 1) s_noclipSpeedIdx++;
			if (bNcMinus && s_noclipSpeedIdx > 0) s_noclipSpeedIdx--;

			if (bFill) { FillArmorAndSnacks(); Game::Print::PrintBottomCentre("Health, armor & snacks ~g~Refilled~s~."); }
			if (bAttack)
			{
				Ped me = PLAYER_PED_ID();
				Vector3 p = GET_ENTITY_COORDS(me, TRUE);
				Ped target = 0;
				if (GET_CLOSEST_PED(p.x, p.y, p.z, 60.0f, TRUE, TRUE, &target, FALSE, FALSE, -1) &&
					DOES_ENTITY_EXIST(target) && target != me)
				{
					SET_PED_AS_ENEMY(target, TRUE);
					TASK_COMBAT_PED(target, me, 0, 16);
					Game::Print::PrintBottomCentre("Nearest ped is now ~r~hostile~s~!");
				}
				else
				{
					Game::Print::PrintBottomCentre("No nearby ped found.");
				}
			}
		}

		// =========================================================================
		// BeachMenu157 / WildeModz "Custom Cars" (exact 23 presets from user photo)
		// =========================================================================
		struct BeachCustomCarPreset
		{
			const char* label;
			const char* model;
			int pCol;
			int sCol;
			int pearl;
			int wheelCol;
			int windowTint;
			bool armored;
			bool driftGrip;
			bool neonOn;
			BYTE nr, ng, nb;
			const char* plate;
		};

		static Vehicle SpawnTunedVehicleBase(const char* modelName, const char* plate, int pCol, int sCol, int pearl, int wheelCol, int tint, bool armored, bool neonOn, BYTE nr, BYTE ng, BYTE nb)
		{
			Model m = GET_HASH_KEY(modelName);
			if (!m.IsInCdImage() || !m.IsVehicle())
			{
				Game::Print::PrintBottomCentre(std::string("~r~Model not in game RPF: ") + modelName);
				return 0;
			}
			if (!m.Load(3000))
			{
				Game::Print::PrintBottomCentre(std::string("~r~Failed to load model: ") + modelName);
				return 0;
			}

			Ped ped = PLAYER_PED_ID();
			Vector3 pos = GET_ENTITY_COORDS(ped, TRUE);
			float heading = GET_ENTITY_HEADING(ped);

			if (IS_PED_IN_ANY_VEHICLE(ped, FALSE))
			{
				Vehicle oldV = GET_VEHICLE_PED_IS_IN(ped, FALSE);
				if (DOES_ENTITY_EXIST(oldV))
				{
					SET_ENTITY_AS_MISSION_ENTITY(oldV, TRUE, TRUE);
					DELETE_VEHICLE(&oldV);
				}
			}

			Vehicle veh = CREATE_VEHICLE(m.hash, pos.x, pos.y, pos.z + 0.5f, heading, TRUE, TRUE, FALSE);
			if (!DOES_ENTITY_EXIST(veh))
				return 0;

			SET_ENTITY_AS_MISSION_ENTITY(veh, TRUE, TRUE);
			SET_VEHICLE_ON_GROUND_PROPERLY(veh, 5.0f);
			SET_PED_INTO_VEHICLE(ped, veh, -1);
			SET_VEHICLE_ENGINE_ON(veh, TRUE, TRUE, FALSE);
			SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
			SET_VEHICLE_HAS_STRONG_AXLES(veh, TRUE);

			SET_VEHICLE_MOD_KIT(veh, 0);
			const int maxSlots[] = { 11, 12, 13, 15, 16, 0, 1, 2, 3, 4, 6, 7, 10 };
			for (int slot : maxSlots)
			{
				int count = GET_NUM_VEHICLE_MODS(veh, slot);
				if (count > 0)
					SET_VEHICLE_MOD(veh, slot, count - 1, FALSE);
			}
			TOGGLE_VEHICLE_MOD(veh, 18, TRUE);
			TOGGLE_VEHICLE_MOD(veh, 22, TRUE);
			SET_VEHICLE_TYRES_CAN_BURST(veh, FALSE);
			SET_VEHICLE_COLOURS(veh, pCol, sCol);
			SET_VEHICLE_EXTRA_COLOURS(veh, pearl, wheelCol);
			SET_VEHICLE_WINDOW_TINT(veh, tint);
			SET_VEHICLE_NUMBER_PLATE_TEXT_INDEX(veh, 1);
			if (plate && plate[0] != '\0')
				SET_VEHICLE_NUMBER_PLATE_TEXT(veh, plate);

			if (armored)
			{
				SET_ENTITY_PROOFS(veh, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE);
				SET_ENTITY_INVINCIBLE(veh, TRUE);
			}
			if (neonOn)
			{
				GTAvehicle gv(veh);
				gv.NeonLightsColour_set(nr, ng, nb);
				gv.SetNeonLightOn(VehicleNeonLight::Left, true);
				gv.SetNeonLightOn(VehicleNeonLight::Right, true);
				gv.SetNeonLightOn(VehicleNeonLight::Front, true);
				gv.SetNeonLightOn(VehicleNeonLight::Back, true);
			}

			m.Unload();
			return veh;
		}

		void Sub_BeachCustomCars()
		{
			static const BeachCustomCarPreset kPresets[] = {
				{ "Feltzer Armored Mod",   "feltzer2",     12, 12, 70,  0, 1, true,  false, true,  140, 90, 255, "I_TESOKE" },
				{ "Osiris Armored Mod",    "osiris",       12,  0, 28,  0, 1, true,  false, true,  255, 40,  40, "I_TESOKE" },
				{ "Adder Armored Mod",     "adder",        12, 12, 111, 0, 1, true,  false, true,  255,255, 255, "I_TESOKE" },
				{ "Turismo Armored Mod",   "turismor",      2,  0, 27,  0, 1, true,  false, true,  255, 30,  30, "I_TESOKE" },
				{ "Zentorno Armored Mod",  "zentorno",     12, 92, 92,  0, 1, true,  false, true,  160, 40, 255, "I_TESOKE" },
				{ "Bullet Armored Mod",    "bullet",        3, 12,  4,  0, 1, true,  false, true,    0,200, 255, "I_TESOKE" },
				{ "Formula 1 Mod",         "formula",      27,111, 27,  0, 0, false, false, false,   0,  0,   0, "F1-MOD"   },
				{ "Torero 2 Mod",          "torero2",      89, 12, 88,  0, 1, false, false, true,  255,215,   0, "I_TESOKE" },
				{ "Comet Mod",             "comet6",        4,  0, 70,  0, 1, false, false, true,    0,180, 255, "I_TESOKE" },
				{ "Comet Retro Mod",       "comet3",      111, 12, 70,111, 1, false, false, true,    0,160, 255, "I_TESOKE" },
				{ "Openwheel 2 Mod",       "openwheel2",   12, 27, 27,  0, 0, false, false, false,   0,  0,   0, "F1-PRO"   },
				{ "Drift Tampa Mod",       "drifttampa",   12, 38, 38,  0, 1, false, true,  true,  255,100,   0, "DRIFT"    },
				{ "Drift Yosemite Mod",    "driftyosemite",27, 12, 28,  0, 1, false, true,  true,  255, 60,   0, "DRIFT"    },
				{ "R5 Turbo 2",            "coureur",      64, 27, 70,111, 1, false, false, false,   0,  0,   0, "R5-TURBO" },
				{ "Nissan Skyline R34",    "elegy",        70,  0, 73,111, 1, false, true,  true,    0,140, 255, "Furious"  },
				{ "Toyota Supra",          "jester3",      38,  0, 88,111, 1, false, true,  true,    0,255, 100, "Furious"  },
				{ "Mazda RX 7",            "zr350",        38, 12, 38,  0, 1, false, true,  true,  255, 80,   0, "Furious"  },
				{ "Dodge Charger",         "dukes3",       12, 12,  0,  0, 1, true,  false, false,   0,  0,   0, "Furious"  },
				{ "Mitsubishi Eclipse",    "penumbra2",    92,  0, 92,  0, 1, false, false, true,    0,255, 140, "Furious"  },
				{ "Mitsubishi Evo VII",    "sultan2",       4, 70, 73,111, 1, false, false, true,    0,180, 255, "Furious"  },
				{ "Bmw M2 v1",             "cypher",       64,  0, 73,  0, 1, false, false, true,    0,140, 255, "BMW-M5"   },
				{ "Bmw M3 Classic",        "sentinel4",   111, 64,111,111, 1, false, false, true,   80,180, 255, "BMW-M3"   },
				{ "Bf Club Mod",           "club",         27, 12, 28,111, 1, false, false, true,  255, 50,  50, "I_TESOKE" },
			};

			AddTitle("Custom Cars (23)");
			for (const auto& p : kPresets)
			{
				bool pressed = false;
				AddOption(p.label, pressed);
				if (pressed)
				{
					Vehicle v = SpawnTunedVehicleBase(p.model, p.plate, p.pCol, p.sCol, p.pearl, p.wheelCol, p.windowTint, p.armored, p.neonOn, p.nr, p.ng, p.nb);
					if (v != 0)
					{
						if (p.driftGrip)
							SET_VEHICLE_REDUCE_GRIP(v, TRUE);
						Game::Print::PrintBottomCentre(std::string("~g~Spawned: ") + p.label);
					}
				}
			}
		}

		// =========================================================================
		// BeachMenu157 "Fun Vehicle" (10 prop-attached / special fun cars)
		// =========================================================================
		static void AttachFunProp(Vehicle veh, const char* propName, float ox, float oy, float oz, float rx, float ry, float rz, bool collision)
		{
			if (!veh || !DOES_ENTITY_EXIST(veh))
				return;
			Model pm = GET_HASH_KEY(propName);
			if (!pm.IsInCdImage() || !pm.Load(2000))
				return;
			Vector3 pos = GET_ENTITY_COORDS(veh, TRUE);
			Object obj = CREATE_OBJECT(pm.hash, pos.x, pos.y, pos.z, TRUE, TRUE, FALSE);
			if (DOES_ENTITY_EXIST(obj))
			{
				SET_ENTITY_AS_MISSION_ENTITY(obj, TRUE, TRUE);
				ATTACH_ENTITY_TO_ENTITY(obj, veh, 0, ox, oy, oz, rx, ry, rz, FALSE, FALSE, collision, FALSE, 2, TRUE, 0);
				if (s_spawnedFunExtras.size() >= 20)
				{
					Entity old = s_spawnedFunExtras.front();
					s_spawnedFunExtras.erase(s_spawnedFunExtras.begin());
					if (DOES_ENTITY_EXIST(old))
					{
						DETACH_ENTITY(old, TRUE, TRUE);
						SET_ENTITY_AS_MISSION_ENTITY(old, TRUE, TRUE);
						DELETE_ENTITY(&old);
					}
				}
				s_spawnedFunExtras.push_back(obj);
			}
			pm.Unload();
		}

		void Sub_BeachFunVehicles()
		{
			AddTitle("Vehicle Fun");
			bool b0 = false, b1 = false, b2 = false, b3 = false, b4 = false;
			bool b5 = false, b6 = false, b7 = false, b8 = false, b9 = false;
			bool bClear = false;

			AddOption("Ramp Truck (Phantom + Barge)", b0);
			AddOption("Bus Truck (Bus + Ramp)", b1);
			AddOption("Modded T20 (EMP + Minigun)", b2);
			AddOption("Snow Scooter (Sanchez + Seashark)", b3);
			AddOption("Ruiner II Parachute", b4);
			AddOption("Sofa Car (Dune + Sofa)", b5);
			AddOption("Wheelchair (Caddy2 + Chair)", b6);
			AddOption("Bumper Car (Blista + Bumper)", b7);
			AddOption("Wheelbarrow Bike (Bati)", b8);
			AddOption("Shopping Trolley Bike (CarbonRS)", b9);
			AddBreak("--- Cleanup ---");
			AddOption("Clear Fun Props", bClear);

			if (b0) { Vehicle v = SpawnTunedVehicleBase("phantom", "RAMP", 12, 0, 27, 0, 1, true, true, 255, 100, 0); AttachFunProp(v, "prop_lev_des_barge_01", 0.0f, 3.0f, -0.5f, 0.0f, 0.0f, 90.0f, true); }
			if (b1) { Vehicle v = SpawnTunedVehicleBase("bus", "BUST", 12, 27, 27, 0, 1, true, false, 0, 0, 0); AttachFunProp(v, "prop_mp_ramp_01", 0.0f, 7.2f, -0.8f, 0.0f, 0.0f, 180.0f, true); }
			if (b2) { Vehicle v = SpawnTunedVehicleBase("t20", "T20MOD", 12, 12, 70, 0, 1, true, true, 140, 90, 255); AttachFunProp(v, "hei_prop_heist_emp", 0.0f, -1.6f, 0.55f, 0.0f, 0.0f, 0.0f, false); AttachFunProp(v, "prop_minigun_01", 0.0f, 1.3f, 0.55f, 0.0f, 0.0f, 0.0f, false); }
			if (b3) {
				Vehicle v = SpawnTunedVehicleBase("sanchez", "SNOW", 111, 70, 70, 111, 0, true, false, 0, 0, 0);
				if (v) {
					SET_ENTITY_VISIBLE(v, FALSE, FALSE);
					Model sm = GET_HASH_KEY("seashark");
					if (sm.IsInCdImage() && sm.Load(2000)) {
						Vector3 pos = GET_ENTITY_COORDS(v, TRUE);
						Vehicle jet = CREATE_VEHICLE(sm.hash, pos.x, pos.y, pos.z, GET_ENTITY_HEADING(v), TRUE, TRUE, FALSE);
						if (DOES_ENTITY_EXIST(jet)) {
							SET_ENTITY_AS_MISSION_ENTITY(jet, TRUE, TRUE);
							ATTACH_ENTITY_TO_ENTITY(jet, v, 0, 0.0f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f, FALSE, FALSE, FALSE, FALSE, 2, TRUE, 0);
							s_spawnedFunExtras.push_back(jet);
						}
						sm.Unload();
					}
				}
			}
			if (b4) { SpawnTunedVehicleBase("ruiner2", "JUMP", 12, 27, 27, 0, 1, true, true, 255, 0, 0); }
			if (b5) { Vehicle v = SpawnTunedVehicleBase("dune", "SOFA", 12, 0, 0, 0, 0, true, false, 0, 0, 0); if (v) SET_ENTITY_VISIBLE(v, FALSE, FALSE); AttachFunProp(v, "prop_t_sofa", 0.0f, -0.2f, 0.15f, 0.0f, 0.0f, 180.0f, false); }
			if (b6) { Vehicle v = SpawnTunedVehicleBase("caddy2", "CHAIR", 111, 0, 0, 0, 0, true, false, 0, 0, 0); if (v) SET_ENTITY_VISIBLE(v, FALSE, FALSE); AttachFunProp(v, "prop_wheelchair_01", 0.0f, -0.1f, 0.1f, 0.0f, 0.0f, 180.0f, false); }
			if (b7) { Vehicle v = SpawnTunedVehicleBase("blista", "BUMP", 27, 0, 0, 0, 0, true, false, 0, 0, 0); if (v) SET_ENTITY_VISIBLE(v, FALSE, FALSE); AttachFunProp(v, "prop_bumper_car_01", 0.0f, 0.0f, 0.25f, 0.0f, 0.0f, 180.0f, false); }
			if (b8) { Vehicle v = SpawnTunedVehicleBase("bati", "BARROW", 12, 0, 0, 0, 0, true, false, 0, 0, 0); if (v) SET_ENTITY_VISIBLE(v, FALSE, FALSE); AttachFunProp(v, "prop_wheelbarrow01a", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false); }
			if (b9) { Vehicle v = SpawnTunedVehicleBase("carbonrs", "CART", 12, 0, 0, 0, 0, true, false, 0, 0, 0); if (v) SET_ENTITY_VISIBLE(v, FALSE, FALSE); AttachFunProp(v, "prop_rub_trolley01a", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false); }
			if (bClear) {
				for (Entity e : s_spawnedFunExtras) {
					if (DOES_ENTITY_EXIST(e)) { DETACH_ENTITY(e, TRUE, TRUE); SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE); DELETE_ENTITY(&e); }
				}
				s_spawnedFunExtras.clear();
				Game::Print::PrintBottomCentre("Cleared attached fun props.");
			}
		}

		// =========================================================================
		// Velora + Crystalis: Handling Editor, Always Drift, Chrome Wheels, Unlock Doors & Noclip
		// =========================================================================
		void Sub_HandlingAndDoors()
		{
			bool bSlipPlus = false, bSlipMinus = false;
			bool bTorquePlus = false, bTorqueMinus = false;
			bool bTopPlus = false, bTopMinus = false;
			bool bDownPlus = false, bDownMinus = false;
			bool bChromeWheels = false, bFullChrome = false, bBulletproof = false;
			bool bPresetDrift = false, bPresetTrack = false, bReset = false;
			bool bUnlockCur = false, bUnlockNear = false, bOpenDoors = false, bCloseDoors = false;
			bool bNcPlus = false, bNcMinus = false;

			AddTitle("Handling & Doors");
			AddBreak("--- Drift & Handling ---");
			AddToggle("Always Drift (Low Grip Tyres)", s_alwaysDrift);
			AddTexter("Drift Slip Level (0-3)", s_driftSlipIdx, s_driftSlipLabels, null, bSlipPlus, bSlipMinus);
			AddTexter("Engine Torque / Power", s_torqueMultIdx, s_torqueLabels, null, bTorquePlus, bTorqueMinus);
			AddTexter("Top Speed Boost", s_topSpeedIdx, s_topSpeedLabels, null, bTopPlus, bTopMinus);
			AddTexter("Track Downforce (Glue)", s_downforceIdx, s_downforceLabels, null, bDownPlus, bDownMinus);
			AddToggle("Zero Gravity Vehicle", s_vehZeroGrav);
			AddOption("Preset: Drift Tune + Chrome", bPresetDrift);
			AddOption("Preset: Track Grip + Power", bPresetTrack);
			AddOption("Reset Vehicle Handling", bReset);

			AddBreak("--- Wheels & Paint ---");
			AddOption("Chrome Wheels (Color 120)", bChromeWheels);
			AddOption("Full Chrome Car + Wheels", bFullChrome);
			AddOption("Bulletproof Tyres", bBulletproof);

			AddBreak("--- Doors ---");
			AddOption("Unlock Current Car Doors", bUnlockCur);
			AddOption("Unlock Closest Car (25m)", bUnlockNear);
			AddToggle("Auto Unlock Nearby Cars", s_autoUnlockNearby);
			AddOption("Open All Doors", bOpenDoors);
			AddOption("Close All Doors", bCloseDoors);

			AddBreak("--- Flight ---");
			AddToggle("Noclip (Foot or Vehicle)", s_noclip);
			AddTexter("Noclip Speed", s_noclipSpeedIdx, s_noclipSpeedLabels, null, bNcPlus, bNcMinus);

			if (bSlipPlus && s_driftSlipIdx < 3) s_driftSlipIdx++;
			if (bSlipMinus && s_driftSlipIdx > 0) s_driftSlipIdx--;
			if (bTorquePlus && s_torqueMultIdx < static_cast<int>(s_torqueLabels.size()) - 1) s_torqueMultIdx++;
			if (bTorqueMinus && s_torqueMultIdx > 0) s_torqueMultIdx--;
			if (bTopPlus && s_topSpeedIdx < static_cast<int>(s_topSpeedLabels.size()) - 1) s_topSpeedIdx++;
			if (bTopMinus && s_topSpeedIdx > 0) s_topSpeedIdx--;
			if (bDownPlus && s_downforceIdx < static_cast<int>(s_downforceLabels.size()) - 1) s_downforceIdx++;
			if (bDownMinus && s_downforceIdx > 0) s_downforceIdx--;
			if (bNcPlus && s_noclipSpeedIdx < static_cast<int>(s_noclipSpeedLabels.size()) - 1) s_noclipSpeedIdx++;
			if (bNcMinus && s_noclipSpeedIdx > 0) s_noclipSpeedIdx--;

			Ped ped = PLAYER_PED_ID();
			Vehicle curVeh = (DOES_ENTITY_EXIST(ped) && IS_PED_IN_ANY_VEHICLE(ped, FALSE)) ? GET_VEHICLE_PED_IS_IN(ped, FALSE) : 0;

			if (bPresetDrift)
			{
				s_alwaysDrift = true;
				s_driftSlipIdx = 2;
				s_torqueMultIdx = 3; // 4x
				s_topSpeedIdx = 3;   // +100%
				s_downforceIdx = 0;
				s_vehZeroGrav = false;
				if (curVeh != 0 && DOES_ENTITY_EXIST(curVeh)) ApplyChromeWheels(curVeh, false);
				Game::Print::PrintBottomCentre("Drift Tune + Chrome Wheels ~g~Applied~s~.");
			}
			if (bPresetTrack)
			{
				s_alwaysDrift = false;
				s_torqueMultIdx = 4; // 8x
				s_topSpeedIdx = 4;   // +200%
				s_downforceIdx = 3;  // Glue
				s_vehZeroGrav = false;
				if (curVeh != 0 && DOES_ENTITY_EXIST(curVeh)) SET_VEHICLE_TYRES_CAN_BURST(curVeh, FALSE);
				Game::Print::PrintBottomCentre("Track Grip + Power ~g~Applied~s~.");
			}
			if (bReset)
			{
				s_alwaysDrift = false;
				s_driftSlipIdx = 2;
				s_torqueMultIdx = 0;
				s_topSpeedIdx = 0;
				s_downforceIdx = 0;
				s_vehZeroGrav = false;
				if (curVeh != 0 && DOES_ENTITY_EXIST(curVeh)) ResetHandlingOnVeh(curVeh);
				Game::Print::PrintBottomCentre("Handling ~y~Reset~s~ to stock.");
			}
			if (bChromeWheels)
			{
				if (curVeh != 0 && DOES_ENTITY_EXIST(curVeh))
				{
					ApplyChromeWheels(curVeh, false);
					Game::Print::PrintBottomCentre("Chrome Wheels ~g~Applied~s~.");
				}
				else Game::Print::PrintBottomCentre("~r~Enter a vehicle first.");
			}
			if (bFullChrome)
			{
				if (curVeh != 0 && DOES_ENTITY_EXIST(curVeh))
				{
					ApplyChromeWheels(curVeh, true);
					Game::Print::PrintBottomCentre("Full Chrome ~g~Applied~s~.");
				}
				else Game::Print::PrintBottomCentre("~r~Enter a vehicle first.");
			}
			if (bBulletproof)
			{
				if (curVeh != 0 && DOES_ENTITY_EXIST(curVeh))
				{
					SET_VEHICLE_TYRES_CAN_BURST(curVeh, FALSE);
					Game::Print::PrintBottomCentre("Bulletproof Tyres ~g~Enabled~s~.");
				}
				else Game::Print::PrintBottomCentre("~r~Enter a vehicle first.");
			}
			if (bUnlockCur)
			{
				if (curVeh != 0 && DOES_ENTITY_EXIST(curVeh))
				{
					UnlockVehicleDoors(curVeh);
					Game::Print::PrintBottomCentre("Current car doors ~g~Unlocked~s~.");
				}
				else Game::Print::PrintBottomCentre("~r~Enter a vehicle first.");
			}
			if (bUnlockNear)
			{
				Vector3 p = GET_ENTITY_COORDS(ped, TRUE);
				Vehicle nearVeh = GET_CLOSEST_VEHICLE(p.x, p.y, p.z, 25.0f, 0, 71);
				if (nearVeh != 0 && DOES_ENTITY_EXIST(nearVeh))
				{
					UnlockVehicleDoors(nearVeh);
					Game::Print::PrintBottomCentre("Closest car doors ~g~Unlocked~s~.");
				}
				else Game::Print::PrintBottomCentre("No vehicle within 25m.");
			}
			if (bOpenDoors)
			{
				if (curVeh != 0 && DOES_ENTITY_EXIST(curVeh))
				{
					UnlockVehicleDoors(curVeh);
					for (int d = 0; d < 8; d++) SET_VEHICLE_DOOR_OPEN(curVeh, d, FALSE, FALSE);
					Game::Print::PrintBottomCentre("All doors ~g~Opened~s~.");
				}
			}
			if (bCloseDoors)
			{
				if (curVeh != 0 && DOES_ENTITY_EXIST(curVeh))
				{
					for (int d = 0; d < 8; d++) SET_VEHICLE_DOOR_SHUT(curVeh, d, FALSE);
					Game::Print::PrintBottomCentre("All doors ~y~Closed~s~.");
				}
			}
		}
	}
}
