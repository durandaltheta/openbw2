#include "engine/bwgame.h"

namespace bwgame {

void state_functions::update_unit_status_timers(unit_t* u) {
		if (u->stasis_timer) {
			--u->stasis_timer;
			if (!u->stasis_timer) {
				remove_stasis(u);
			}
		}
		if (u->stim_timer) {
			--u->stim_timer;
			if (!u->stim_timer) {
				update_unit_speed(u);
			}
		}
		if (u->ensnare_timer) {
			--u->ensnare_timer;
			if (!u->ensnare_timer) {
				remove_ensnare(u);
			}
		}
		if (u->defensive_matrix_timer) {
			--u->defensive_matrix_timer;
			if (!u->defensive_matrix_timer) {
				deal_defensive_matrix_damage(u, u->defensive_matrix_hp);
			}
		}
		if (u->irradiate_timer) {
			--u->irradiate_timer;
			deal_irradiate_damage(u);
			if (!u->irradiate_timer) {
				remove_irradiate(u);
			}
		}
		if (u->lockdown_timer) {
			--u->lockdown_timer;
			if (!u->lockdown_timer) {
				remove_lockdown(u);
			}
		}
		if (u->maelstrom_timer) {
			--u->maelstrom_timer;
			if (!u->maelstrom_timer) {
				remove_maelstrom(u);
			}
		}
		if (u->plague_timer) {
			--u->plague_timer;
			if (!u_invincible(u)) {
				auto damage = fp8::integer(get_weapon_type(WeaponTypes::Plague)->damage_amount) / 76;
				if (u->hp > damage) unit_deal_damage(u, damage, nullptr, ~0, true);
			}
			if (!u->plague_timer) {
				remove_plague(u);
			}
		}
		if (u->storm_timer) --u->storm_timer;
		int prev_acid_spore_count = u->acid_spore_count;
		if (prev_acid_spore_count) {
			for (auto& v : u->acid_spore_time) {
				if (!v) continue;
				--v;
				if (!v) --u->acid_spore_count;
			}
			if (u->acid_spore_count) {
				update_acid_spore_image(u);
			} else {
				remove_acid_spores(u);
			}
		}

	}

void state_functions::unit_gather_resources_from(unit_t* u, unit_t* resource) {
		const image_type_t* image_type = nullptr;
		bool is_minerals = false;
		switch (resource->unit_type->id) {
		case UnitTypes::Terran_Refinery:
			image_type = get_image_type(ImageTypes::IMAGEID_Terran_Gas_Tank_Type1);
			break;
		case UnitTypes::Protoss_Assimilator:
			image_type = get_image_type(ImageTypes::IMAGEID_Protoss_Gas_Orb_Type1);
			break;
		case UnitTypes::Zerg_Extractor:
			image_type = get_image_type(ImageTypes::IMAGEID_Zerg_Gas_Sac_Type1);
			break;
		case UnitTypes::Resource_Mineral_Field:
		case UnitTypes::Resource_Mineral_Field_Type_2:
		case UnitTypes::Resource_Mineral_Field_Type_3:
			image_type = get_image_type(ImageTypes::IMAGEID_Mineral_Chunk_Type1);
			is_minerals = true;
			break;
		default:
			break;
		}
		if (!image_type) return;
		int gathered = 0;
		if (resource->building.resource.resource_count < 8) {
			image_type = get_image_type((ImageTypes)((int)image_type->id + 1));
			if (is_minerals) {
				gathered = resource->building.resource.resource_count;
				kill_unit(resource);
			} else {
				resource->building.resource.resource_count = 0;
				gathered = 2;
			}
		} else {
			set_unit_resources(resource, resource->building.resource.resource_count - 8);
			gathered = 8;
			if (is_minerals) {
				if (resource->building.resource.resource_count == 0) {
					kill_unit(resource);
				}
			} else {
				if (resource->building.resource.resource_count < 8) {
					// todo: out of gas error message/sound callback?
				}
			}
		}
		if (gathered) {
			if (u->carrying_flags & 3) {
				destroy_carrying_images(u);
				u->carrying_flags = 0;
			}
			if (u->carrying_flags == 0) {
				if (is_minerals) u->carrying_flags = 2;
				else u->carrying_flags = 1;
				u->worker.resources_carried = gathered;
				image_t* image = create_image(image_type, u->sprite, {}, image_order_above);
				if (image) {
					if (!i_flag(image, image_t::flag_uses_special_offset)) {
						i_set_flag(image, image_t::flag_uses_special_offset);
						update_image_special_offset(image);
					}
				}
			}
		}
	}

bool state_functions::can_place_building(const unit_t* u, int owner, const unit_type_t* unit_type, xy pos, bool check_undetected_units, bool check_invisible_tiles) const {
		xy_t<size_t> tile_pos;
		tile_pos.x = (pos.x - unit_type->placement_size.x / 2) / 32u;
		tile_pos.y = (pos.y - unit_type->placement_size.y / 2) / 32u;
		xy_t<size_t> tile_size;
		tile_size.x = unit_type->placement_size.x / 32u;
		tile_size.y = unit_type->placement_size.y / 32u;
		if (tile_pos.x >= game_st.map_tile_width) return false;
		if (tile_pos.y >= game_st.map_tile_height) return false;
		if (tile_pos.x + tile_size.x > game_st.map_tile_width) return false;
		if (tile_pos.y + tile_size.y > game_st.map_tile_height) return false;
		if (u && !u_flying(u) && !u_grounded_building(u) && !is_reachable(u, xy(int(tile_pos.x * 32), int(tile_pos.y * 32)))) return false;

		int visibility_mask = 1 << owner;

		if (unit_is_refinery(unit_type)) {
			xy gas_placement_size = get_unit_type(UnitTypes::Resource_Vespene_Geyser)->placement_size;
			tile_size.x = gas_placement_size.x / 32u;
			tile_size.y = gas_placement_size.y / 32u;

			bool any_visible = false;
			for (size_t y = tile_pos.y; y != tile_pos.y + tile_size.y; ++y) {
				for (size_t x = tile_pos.x; x != tile_pos.x + tile_size.x; ++x) {
					auto& tile = st.tiles[y * game_st.map_tile_width + x];
					if (tile.explored & visibility_mask) return false;
					if (!any_visible && (tile.visible & visibility_mask) == 0) any_visible = true;
				}
			}
			if (!any_visible) return true;

			xy gas_pos(int(tile_pos.x * 32), int(tile_pos.y * 32));
			gas_pos += gas_placement_size / 2;
			return get_building_at_center_position(gas_pos, get_unit_type(UnitTypes::Resource_Vespene_Geyser)) != nullptr;
		}
		if (ut_requires_psionic_matrix(unit_type)) {
			if (!is_in_psionic_matrix(owner, pos)) return false;
		}
		bool is_nydus_exit = u && unit_is_nydus(u);
		if (ut_requires_creep(unit_type) || is_nydus_exit) {
			for (size_t y = tile_pos.y; y != tile_pos.y + tile_size.y; ++y) {
				for (size_t x = tile_pos.x; x != tile_pos.x + tile_size.x; ++x) {
					auto& tile = st.tiles[y * game_st.map_tile_width + x];
					if (tile.explored & visibility_mask) return false;
					if (check_invisible_tiles || is_nydus_exit || ~tile.visible & visibility_mask) {
						if (~tile.flags & tile_t::flag_has_creep) return false;
					}
				}
			}
		} else {
			bool check_unk4 = !unit_is_non_flag_beacon(unit_type);
			bool is_resource_depot = ut_resource_depot(unit_type);
			int flags_mask = tile_t::flag_partially_walkable | tile_t::flag_unbuildable;
			if (unit_race(unit_type) != race_t::zerg) flags_mask |= tile_t::flag_has_creep;

			for (size_t y = tile_pos.y; y != tile_pos.y + tile_size.y; ++y) {
				for (size_t x = tile_pos.x; x != tile_pos.x + tile_size.x; ++x) {
					auto& tile = st.tiles[y * game_st.map_tile_width + x];
					if (tile.explored & visibility_mask) return false;
					if (tile.visible & visibility_mask || (tile.flags & flags_mask) == 0 || (check_unk4 && tile.flags & tile_t::flag_unk4)) {
						if (is_resource_depot) {
							rect bb{xy(32 * ((int)x - 3), 32 * ((int)y - 3)), xy(32 * ((int)x + 4), 32 * ((int)y + 4))};
							for (unit_t* n : find_units_noexpand(bb)) {
								if (ut_resource(n)) return false;
							}
						}
					} else return false;
				}
			}
		}

		for (size_t y = tile_pos.y; y != tile_pos.y + tile_size.y; ++y) {
			for (size_t x = tile_pos.x; x != tile_pos.x + tile_size.x; ++x) {
				auto& tile = st.tiles[y * game_st.map_tile_width + x];
				if (check_invisible_tiles || (tile.visible & visibility_mask) == 0) {
					if (tile.flags & tile_t::flag_occupied) {
						if (!u) return false;
						if (!u_grounded_building(u)) return false;
						if (unit_is_nydus(u)) return false;
						if (us_hidden(u)) return false;
						if (u->unit_finder_bounding_box.from.x >= int(x * 32 + 32)) return false;
						if (u->unit_finder_bounding_box.to.x <= int(x * 32)) return false;
						if (u->unit_finder_bounding_box.from.y >= int(y * 32 + 32)) return false;
						if (u->unit_finder_bounding_box.to.y <= int(y * 32)) return false;
					}
				}
			}
		}

		bool is_addon = ut_addon(unit_type);

		rect search_bb = unit_type_inner_bounding_box(unit_type, xy(int(tile_pos.x * 32), int(tile_pos.y * 32)) + unit_type->placement_size / 2);
		for (const unit_t* n : find_units_noexpand(search_bb)) {
			if (n == u) continue;
			if (is_addon && u_can_move(n)) continue;
			if (u_flying(n)) continue;
			if (u_grounded_building(n)) continue;
			if (unit_is(n, UnitTypes::Spell_Dark_Swarm)) continue;
			if (unit_is(n, UnitTypes::Spell_Disruption_Web)) continue;
			if (u && !check_undetected_units && unit_target_is_undetected(u, n)) continue;

			for (size_t y = tile_pos.y; y != tile_pos.y + tile_size.y; ++y) {
				for (size_t x = tile_pos.x; x != tile_pos.x + tile_size.x; ++x) {
					auto& tile = st.tiles[y * game_st.map_tile_width + x];
					if (check_invisible_tiles || (tile.visible & visibility_mask) == 0) {
						if (n->unit_finder_bounding_box.from.x >= int(x * 32 + 32)) continue;
						if (n->unit_finder_bounding_box.to.x <= int(x * 32)) continue;
						if (n->unit_finder_bounding_box.from.y >= int(y * 32 + 32)) continue;
						if (n->unit_finder_bounding_box.to.y <= int(y * 32)) continue;
						return false;
					}
				}
			}
		}

		return true;
	}

void state_functions::give_unit_to(unit_t* u, int new_owner) {
		bool any_upgrades_granted = false;
		auto grant_tech = [&](TechTypes id) {
			if (!player_has_researched(new_owner, id)) st.tech_researched[new_owner][id] = true;
		};
		auto grant_upgrade = [&](UpgradeTypes id) {
			int level = player_upgrade_level(u->owner, id);
			if (player_upgrade_level(new_owner, id) < level) {
				any_upgrades_granted = true;
				st.upgrade_levels[new_owner][id] = level;
			}
		};
		switch (u->unit_type->id) {
		case UnitTypes::Terran_Marine:
			grant_upgrade(UpgradeTypes::U_238_Shells);
			grant_tech(TechTypes::Stim_Packs);
			break;
		case UnitTypes::Terran_Ghost:
			grant_upgrade(UpgradeTypes::Ocular_Implants);
			grant_upgrade(UpgradeTypes::Moebius_Reactor);
			grant_tech(TechTypes::Lockdown);
			grant_tech(TechTypes::Personnel_Cloaking);
			break;
		case UnitTypes::Terran_Vulture:
			grant_upgrade(UpgradeTypes::Ion_Thrusters);
			grant_tech(TechTypes::Spider_Mines);
			break;
		case UnitTypes::Terran_Goliath:
			grant_upgrade(UpgradeTypes::Charon_Boosters);
			break;
		case UnitTypes::Terran_Siege_Tank_Tank_Mode:
			grant_tech(TechTypes::Tank_Siege_Mode);
			break;
		case UnitTypes::Terran_Wraith:
			grant_upgrade(UpgradeTypes::Apollo_Reactor);
			grant_tech(TechTypes::Cloaking_Field);
			break;
		case UnitTypes::Terran_Science_Vessel:
			grant_upgrade(UpgradeTypes::Titan_Reactor);
			grant_tech(TechTypes::Defensive_Matrix);
			grant_tech(TechTypes::Irradiate);
			grant_tech(TechTypes::EMP_Shockwave);
			break;
		case UnitTypes::Terran_Battlecruiser:
			grant_upgrade(UpgradeTypes::Colossus_Reactor);
			grant_tech(TechTypes::Yamato_Gun);
			break;
		case UnitTypes::Terran_Siege_Tank_Siege_Mode:
			grant_tech(TechTypes::Tank_Siege_Mode);
			break;
		case UnitTypes::Terran_Firebat:
			grant_tech(TechTypes::Stim_Packs);
			break;
		case UnitTypes::Terran_Medic:
			grant_upgrade(UpgradeTypes::Caduceus_Reactor);
			grant_tech(TechTypes::Healing);
			grant_tech(TechTypes::Restoration);
			grant_tech(TechTypes::Optical_Flare);
			break;
		case UnitTypes::Zerg_Zergling:
			grant_upgrade(UpgradeTypes::Metabolic_Boost);
			grant_upgrade(UpgradeTypes::Adrenal_Glands);
			grant_tech(TechTypes::Burrowing);
			break;
		case UnitTypes::Zerg_Hydralisk:
			grant_upgrade(UpgradeTypes::Muscular_Augments);
			grant_upgrade(UpgradeTypes::Grooved_Spines);
			grant_tech(TechTypes::Burrowing);
			grant_tech(TechTypes::Lurker_Aspect);
			break;
		case UnitTypes::Zerg_Ultralisk:
			grant_upgrade(UpgradeTypes::Anabolic_Synthesis);
			grant_upgrade(UpgradeTypes::Chitinous_Plating);
			break;
		case UnitTypes::Zerg_Drone:
			grant_tech(TechTypes::Burrowing);
			break;
		case UnitTypes::Zerg_Overlord:
			grant_upgrade(UpgradeTypes::Ventral_Sacs);
			grant_upgrade(UpgradeTypes::Antennae);
			grant_upgrade(UpgradeTypes::Pneumatized_Carapace);
			break;
		case UnitTypes::Zerg_Queen:
			grant_upgrade(UpgradeTypes::Gamete_Meiosis);
			grant_tech(TechTypes::Infestation);
			grant_tech(TechTypes::Parasite);
			grant_tech(TechTypes::Spawn_Broodlings);
			grant_tech(TechTypes::Ensnare);
			break;
		case UnitTypes::Zerg_Defiler:
			grant_upgrade(UpgradeTypes::Metasynaptic_Node);
			grant_tech(TechTypes::Burrowing);
			grant_tech(TechTypes::Dark_Swarm);
			grant_tech(TechTypes::Plague);
			grant_tech(TechTypes::Consume);
			break;
		case UnitTypes::Zerg_Infested_Terran:
			grant_tech(TechTypes::Burrowing);
			break;
		case UnitTypes::Protoss_Corsair:
			grant_upgrade(UpgradeTypes::Argus_Jewel);
			grant_tech(TechTypes::Disruption_Web);
			break;
		case UnitTypes::Protoss_Dark_Templar:
			grant_tech(TechTypes::Dark_Archon_Meld);
			break;
		case UnitTypes::Protoss_Dark_Archon:
			grant_upgrade(UpgradeTypes::Argus_Talisman);
			grant_tech(TechTypes::Mind_Control);
			grant_tech(TechTypes::Feedback);
			grant_tech(TechTypes::Maelstrom);
			break;
		case UnitTypes::Protoss_Zealot:
			grant_upgrade(UpgradeTypes::Leg_Enhancements);
			break;
		case UnitTypes::Protoss_Dragoon:
			grant_upgrade(UpgradeTypes::Singularity_Charge);
			break;
		case UnitTypes::Protoss_High_Templar:
			grant_upgrade(UpgradeTypes::Khaydarin_Amulet);
			grant_tech(TechTypes::Archon_Warp);
			grant_tech(TechTypes::Psionic_Storm);
			grant_tech(TechTypes::Hallucination);
			break;
		case UnitTypes::Protoss_Shuttle:
			grant_upgrade(UpgradeTypes::Gravitic_Drive);
			break;
		case UnitTypes::Protoss_Scout:
			grant_upgrade(UpgradeTypes::Apial_Sensors);
			grant_upgrade(UpgradeTypes::Gravitic_Thrusters);
			break;
		case UnitTypes::Protoss_Arbiter:
			grant_upgrade(UpgradeTypes::Khaydarin_Core);
			grant_tech(TechTypes::Recall);
			grant_tech(TechTypes::Stasis_Field);
			break;
		case UnitTypes::Protoss_Carrier:
			grant_upgrade(UpgradeTypes::Carrier_Capacity);
			break;
		case UnitTypes::Protoss_Reaver:
			grant_upgrade(UpgradeTypes::Scarab_Damage);
			grant_upgrade(UpgradeTypes::Reaver_Capacity);
			break;
		case UnitTypes::Protoss_Observer:
			grant_upgrade(UpgradeTypes::Sensor_Array);
			grant_upgrade(UpgradeTypes::Gravitic_Boosters);
			break;
		case UnitTypes::Zerg_Lurker:
			grant_tech(TechTypes::Lurker_Aspect);
			break;
		default:
			break;
		}
		on_unit_deselect(u);
		if (u_grounded_building(u)) {
			if (!u->build_queue.empty() && u->build_queue.front()->id <= UnitTypes::Spell_Disruption_Web) {
				cancel_build_queue(u);
				sprite_run_anim(u->sprite, iscript_anims::WorkingToIdle);
			}
			if (unit_is_researching(u)) cancel_research(u);
			if (unit_is_upgrading(u)) cancel_upgrade(u);
		}
		if (unit_is_reaver(u) || unit_is_carrier(u)) {
			cancel_build_queue(u);
			u->current_build_unit = nullptr;
			u->secondary_order_state = 0;
		}
		set_unit_owner(u, new_owner, true);
		if (new_owner < 8) set_sprite_owner(u, new_owner);
		if (any_upgrades_granted) apply_upgrades_to_player_units(new_owner);
		bool idle = u_completed(u);
		if (u_loaded(u)) idle = false;
		else if (u_grounded_building(u) && u->secondary_order_type->id == Orders::BuildAddon && u->current_build_unit && !u_completed(u->current_build_unit)) idle = false;
		else if (ut_powerup(u)) idle = false;
		else if (unit_is(u, UnitTypes::Protoss_Interceptor)) idle = false;
		else if (unit_is(u, UnitTypes::Protoss_Scarab)) idle = false;
		else if (unit_is(u, UnitTypes::Terran_Nuclear_Missile)) idle = false;
		if (idle) {
			if (st.players[new_owner].controller == player_t::controller_rescue_passive) {
				set_unit_order(u, get_order_type(Orders::RescuePassive));
			} else if (st.players[new_owner].controller == player_t::controller_neutral) {
				set_unit_order(u, get_order_type(Orders::Neutral));
			} else {
				set_unit_order(u, u->unit_type->human_ai_idle);
			}
		}

	}

const order_type_t* state_functions::get_default_order(size_t action, const unit_t* u, xy pos, const unit_t* target, const unit_type_t* target_unit_type) const {
		const order_type_t* order;
		switch (action) {
		case 0:
			return nullptr;
		case 1:
			if (u_grounded_building(u)) return nullptr;
			else if (target) {
				if (unit_is_special_beacon(target) || ut_powerup(target)) return get_order_type(Orders::Move);
				else if (unit_target_is_enemy(u, target)) return get_order_type(Orders::AttackDefault);
				else if (unit_provides_space(target) && unit_can_load_target(target, u)) return get_order_type(Orders::EnterTransport);
				else if (u_burrowed(target)) return get_order_type(Orders::Move);
				else return get_order_type(Orders::Follow);
			} else {
				if (target_unit_type) return get_order_type(Orders::RightClickAction);
				else return get_order_type(Orders::Move);
			}
		case 2:
			if (u_grounded_building(u)) {
				if (unit_is_factory(u)) {
					if (target) return get_order_type(Orders::RallyPointUnit);
					else return get_order_type(Orders::RallyPointTile);
				} else return nullptr;
			} else if (target) {
				if (unit_provides_space(u) && unit_can_load_target(u, target)) return get_order_type(Orders::PickupTransport);
				else if (unit_provides_space(target) && unit_can_load_target(target, u)) return get_order_type(Orders::EnterTransport);
				else if (u_burrowed(target)) return get_order_type(Orders::Move);
				else if (unit_is_queen(u) && !u_invincible(target) && unit_can_be_infested(target)) return get_order_type(Orders::CastInfestation);
				else if (unit_is(u, UnitTypes::Terran_Medic)) return get_order_type(Orders::HealMove);
				else return get_order_type(Orders::Follow);
			} else {
				if (unit_is_queen(u) && target_unit_type) return get_order_type(Orders::RightClickAction);
				else return get_order_type(Orders::Move);
			}
		case 3:
			if (!target || unit_is_special_beacon(target) || ut_powerup(target)) return u->unit_type->return_to_idle;
			else if (unit_target_is_enemy(u, target)) return get_order_type(Orders::AttackDefault);
			else return u->unit_type->return_to_idle;
		case 4:
			if (auto* o = target ? get_default_gather_order(u, target) : nullptr) return o;
			else return get_default_order(1, u, pos, target, target_unit_type);
		case 5:
			if (!target) return get_default_order(1, u, pos, target, target_unit_type);
			order = get_default_gather_order(u, target);
			if (order) return order;
			if (u_grounded_building(target) && !u_completed(target)) {
				if (target->owner == u->owner && unit_race(target) == race_t::terran) {
					if (!ut_addon(target)) {
						if (!target->connected_unit || target->connected_unit->order_target.unit != target) {
							return get_order_type(Orders::ConstructingBuilding);
						}
					}
				}
			} else if (st.alliances[u->owner][target->owner]) {
				bool can_enter = unit_provides_space(target) && unit_can_load_target(target, u);
				if ((ut_building(target) || !can_enter) && unit_race(target) == race_t::terran && ut_mechanical(target) && u_completed(target) && target->hp < target->unit_type->hitpoints) {
					return get_order_type(Orders::Repair);
				} else if (can_enter) {
					return get_order_type(Orders::EnterTransport);
				}
			}
			return get_default_order(1, u, pos, target, target_unit_type);
		case 6:
			return nullptr;
		default:
			error("get_default_order: unknown action %u", action);
		}
		return nullptr;
	}

bool state_functions::carrier_reaver_attack(unit_t* u, int acquire_range, int max_ground_distance) {
		bool can_move = u->order_type->id != Orders::CarrierHoldPosition && u->order_type->id != Orders::ReaverHoldPosition;
		if (!can_move && u_movement_flag(u, 2)) stop_unit(u);
		unit_t* target = u->order_target.unit;
		auto can_attack_target = [&]() {
			if (unit_can_see_target(u, target) && unit_target_in_range(u, target, acquire_range + unit_target_movement_range(u, target))) {
				if (max_ground_distance == 0 || unit_long_path_distance(u, u->sprite->position, u->order_target.pos) < max_ground_distance) {
					return true;
				}
			}
			return false;
		};
		if (target) {
			if (u_invincible(target) || !unit_can_attack_target(u, target)) {
				if (u->auto_target_unit == target) u->auto_target_unit = nullptr;
				u->order_target.unit = nullptr;
			} else {
				u->order_target.pos = target->sprite->position;
				if (can_attack_target()) {
					stop_unit(u);
				} else {
					if (!can_move || u_ready_to_attack(u)) {
						if (u->auto_target_unit == target) u->auto_target_unit = nullptr;
						u->order_target.unit = nullptr;
						return false;
					}
					set_unit_move_target(u, u->order_target.pos);
					set_next_target_waypoint(u, u->order_target.pos);
				}
			}
		}
		if (unit_interceptor_count(u) == 0 && (!unit_is_reaver(u) || u->reaver.inside_count + u->reaver.outside_count == 0)) {
			stop_unit(u);
			order_done(u);
			return false;
		}
		if (u->main_order_timer) return false;
		target = u->order_target.unit;
		if (!target) {
			if (!u->order_queue.empty()) {
				activate_next_order(u);
				return false;
			}
		}
		if (!target || u_ready_to_attack(u)) {
			attack_unit_reacquire_target(u);
			if (unit_is_carrier(u) && u->order_target.unit != target) interceptors_attack(u);
			target = u->order_target.unit;
		}
		if (target) {
			if (can_move) {
				if (unit_is_reaver(u)) u->order_type = get_order_type(Orders::ReaverFight);
				else u->order_type = get_order_type(Orders::CarrierFight);
			}
			return can_attack_target();
		} else {
			unit_t* new_target = find_acquire_random_target(u);
			if (!new_target) {
				if (can_move && u->order_type->id != Orders::CarrierIgnore2) {
					if (unit_is_reaver(u)) u->order_type = get_order_type(Orders::Reaver);
					else u->order_type = get_order_type(Orders::Carrier);
				}
				return false;
			}
			if (can_move) {
				if (unit_is_reaver(u)) u->order_type = get_order_type(Orders::ReaverFight);
				else u->order_type = get_order_type(Orders::CarrierFight);
			}
			u->order_target.pos = new_target->sprite->position;
			u_set_status_flag(u, unit_t::status_flag_ready_to_attack);
			if (u->subunit) u_set_status_flag(u->subunit, unit_t::status_flag_ready_to_attack);
			if (max_ground_distance != 0 && unit_long_path_distance(u, u->sprite->position, u->order_target.pos) >= max_ground_distance) return false;
			u->order_target.unit = new_target;
			return true;
		}
	}

void state_functions::order_MoveToMinerals(unit_t* u) {
		if (u->carrying_flags && (u->carrying_flags & 3) == 0) {
			stop_unit(u);
			set_next_target_waypoint(u, u->move_target.pos);
			order_done(u);
			return;
		}
		set_unit_gathering(u);

		auto find_mineral_field = [&](xy pos, int range, bool require_not_being_gathered) {
			rect area{pos - xy(range, range), pos + xy(range, range)};
			int ground_height = get_ground_height_at(pos);
			return find_nearest_unit(pos, area, [&](const unit_t* target) {
				if (!unit_is_mineral_field(target)) return false;
				if (!any_neighbor_tile_unoccupied(target)) return false;
				if (!is_reachable(u->sprite->position, target->sprite->position)) return false;
				if (get_ground_height_at(target->sprite->position) != ground_height) return false;
				if (!unit_position_is_explored(u, target->sprite->position)) return false;
				if (unit_long_path_distance(target, target->sprite->position, u->sprite->position) > 2 * range) return false;
				if (require_not_being_gathered && target->building.resource.is_being_gathered) return false;
				return true;
			});
		};

		unit_t* target = u->order_target.unit;
		if (!target || !unit_is_mineral_field(target)) {
			xy search_pos = u->sprite->position;
			if (u->worker.target_resource_position != xy()) {
				search_pos = u->worker.target_resource_position;
				u->worker.target_resource_position = {};
			}
			target = find_mineral_field(search_pos, 32 * 12, false);
			if (!target) {
				stop_unit(u);
				set_next_target_waypoint(u, u->move_target.pos);
				order_done(u);
				return;
			}
			u->order_target.pos = target->sprite->position;
			u->order_target.unit = target;
			u->order_state = 0;
		}
		if (!ut_resource(target)) error("MoveToMinerals: target is not a resource");
		if (u->order_state == 0) {
			move_to_target_reset(u, u->order_target.unit);
			u->worker.target_resource_position = u->order_target.pos;
			u->worker.target_resource_unit = u->order_target.unit;
			u->order_state = 1;
		} else {
			if (u->order_state == 1) {
				if (!unit_target_in_range(u, target, 10) && !unit_is_at_move_target(u)) return;
				if (target->building.resource.is_being_gathered) {
					unit_t* new_target = find_mineral_field(u->sprite->position, 32 * 8, true);
					if (new_target) {
						move_to_target_reset(u, new_target);
						u->worker.target_resource_position = new_target->sprite->position;
						u->worker.target_resource_unit = new_target;
						u->order_target.unit = new_target;
						u->order_target.pos = new_target->sprite->position;
						return;
					}
				}
				u->order_state = 3;
			}
			if (u->order_state == 3) {
				if (unit_is_at_move_target(u)) {
					if (u_immovable(u)) {
						target = find_mineral_field(u->sprite->position, 32 * 12, false);
						if (target) {
							move_to_target_reset(u, target);
							u->worker.target_resource_position = target->sprite->position;
							u->worker.target_resource_unit = target;
							u->order_target.unit = target;
							u->order_target.pos = target->sprite->position;
						} else order_done(u);
					} else {
						if (u->carrying_flags & 2) {
							set_unit_order(u, get_order_type(Orders::ReturnMinerals));
						} else {
							set_next_target_waypoint(u, u->order_target.pos);
							order_target_t order_target;
							order_target.position = target->sprite->position;
							order_target.unit = target;
							queue_order_front(u, get_order_type(Orders::WaitForMinerals), order_target);
							order_done(u);
						}
					}
				}
			}
		}
	}

void state_functions::order_ReturnMinerals(unit_t* u) {
		if ((u->carrying_flags & 3) == 0) {
			stop_unit(u);
			set_next_target_waypoint(u, u->move_target.pos);
			order_done(u);
			return;
		}
		set_unit_gathering(u);
		unit_t* target = u->order_target.unit;
		if (!target || !unit_is_active_resource_depot(target)) {
			target = nullptr;
			u->order_state = 0;
		}
		if (u->order_state == 0) {
			if (!target) target = find_nearest_active_resource_depot(u);
			if (target) {
				u->order_target.unit = target;
				move_to_target_reset(u, target);
				u->order_state = 1;
			} else {
				u->order_process_timer = 75;
			}
		} else if (u->order_state == 1) {
			if (unit_is_at_move_target(u)) {
				if (u_immovable(u)) {
					u->order_target.unit = nullptr;
					u->order_state = 0;
				} else {
					const order_type_t* next_order_type = nullptr;
					if (u->carrying_flags & 1) next_order_type = get_order_type(Orders::MoveToGas);
					else next_order_type = get_order_type(Orders::MoveToMinerals);
					if (u->worker.target_resource_unit) {
						queue_order_front(u, next_order_type, u->worker.target_resource_unit);
					} else {
						queue_order_front(u, next_order_type, {});
					}
					order_done(u);
					destroy_carrying_images(u);
					if (u->carrying_flags & 2) {
						st.current_minerals[u->owner] += u->worker.resources_carried;
						st.total_minerals_gathered[u->owner] += u->worker.resources_carried;
					} else if (u->carrying_flags & 1) {
						st.current_gas[u->owner] += u->worker.resources_carried;
						st.total_gas_gathered[u->owner] += u->worker.resources_carried;
					}
					u->carrying_flags = 0;
					u->worker.resources_carried = 0;

					if (unit_is_hatchery(target)) {
						for (auto& v : target->building.hatchery.larva_spawn_side_values) {
							if (v) --v;
						}
						auto bb = unit_sprite_inner_bounding_box(target);
						int* val;
						if (u->sprite->position.y < bb.from.y) {
							val = &target->building.hatchery.larva_spawn_side_values[1];
						} else if (u->sprite->position.y > bb.to.y) {
							val = &target->building.hatchery.larva_spawn_side_values[3];
						} else if (u->sprite->position.x < bb.from.x) {
							val = &target->building.hatchery.larva_spawn_side_values[0];
						} else {
							val = &target->building.hatchery.larva_spawn_side_values[2];
						}
						if (*val < 100) *val += 25;
					}
				}
			}
		}
	}

void state_functions::order_ConstructingBuilding(unit_t* u) {
		unit_t* target = u->order_target.unit;
		auto done = [&]() {
			sprite_run_anim(u->sprite, iscript_anims::WalkingToIdle);
			if (target) {
				target->connected_unit = nullptr;
				// todo: callback for sound?
				if (unit_can_gather_gas(u, target)) {
					set_unit_order(u, get_order_type(Orders::Harvest1), target);
				} else {
					order_done(u);
				}
			} else order_done(u);
		};
		if (!target || u_completed(target)) {
			done();
			return;
		}

		bool build = u->order_state >= 4;

		if (u->order_state == 0 || u->order_state == 2) {
			if (u->order_state == 0) {
				move_to_target_reset(u, target);
				u->order_state = 2;
			}
			if (unit_is_at_move_target(u)) {
				if (u_immovable(u) || (target->connected_unit && target->connected_unit != u && target->connected_unit->order_target.unit == target)) {
					order_done(u);
				} else {
					target->connected_unit = u;
					u_unset_status_flag(u, unit_t::status_flag_ground_unit);
					u->sprite->elevation_level = u->unit_type->elevation_level + 1;
					set_queued_order(u, false, get_order_type(Orders::ResetCollision), {});
					set_queued_order(u, false, u->unit_type->return_to_idle, {});
					set_unit_move_target(u, target->sprite->position);
					set_next_target_waypoint(u, target->sprite->position);
					u->order_state = 3;
				}
			}
		} else if (u->order_state == 3) {
			if (unit_is_at_move_target(u)) u->order_state = 4;
		} else if (u->order_state == 4) {
			rect sprite_rect;
			sprite_rect.from = target->sprite->position - xy(int(target->sprite->width / 2), int(target->sprite->height / 2));
			sprite_rect.to = sprite_rect.from + xy((int)target->sprite->width - 1, (int)target->sprite->height - 1);
			rect placement_rect;
			placement_rect.from = target->sprite->position - target->unit_type->placement_size / 2;
			placement_rect.to = placement_rect.from + target->unit_type->placement_size - xy(1, 1);
			rect inside_rect;
			inside_rect.from = placement_rect.from + u->unit_type->dimensions.from + xy(1, 1);
			inside_rect.to = placement_rect.to - u->unit_type->dimensions.to - xy(1, 1);
			if (inside_rect.from.x < sprite_rect.from.x) inside_rect.from.x = sprite_rect.from.x;
			if (inside_rect.from.y < sprite_rect.from.y) inside_rect.from.y = sprite_rect.from.y;
			if (inside_rect.to.x > sprite_rect.to.x) inside_rect.to.x = sprite_rect.to.x;
			if (inside_rect.to.y > sprite_rect.to.y) inside_rect.to.y = sprite_rect.to.y;
			xy pos;
			pos.x = lcg_rand(9, sprite_rect.from.x, sprite_rect.to.x);
			pos.y = lcg_rand(9, sprite_rect.from.y, sprite_rect.to.y);
			pos = restrict_move_target_to_valid_bounds(u, pos);
			if (check_unit_movement_terrain_collision(u, pos - u->sprite->position)) {
				pos.x = lcg_rand(9, inside_rect.from.x, inside_rect.to.x);
				pos.y = lcg_rand(9, inside_rect.from.y, inside_rect.to.y);
				pos = restrict_move_target_to_valid_bounds(u, pos);
			}
			set_unit_move_target(u, pos);
			set_next_target_waypoint(u, pos);
			u->order_target.pos = pos;
			u->order_state = 5;
		} else if (u->order_state == 5) {
			u->order_state = 6;
		} else if (u->order_state == 6) {
			if (xy_length(to_xy_fp8(u->order_target.pos) - u->exact_position).integer_part() <= 20) {
				stop_unit(u);
				set_next_target_waypoint(u, target->sprite->position);
				u->order_target.pos = u->sprite->position + to_xy(direction_xy(xy_direction(u->next_target_waypoint - u->sprite->position), 20));
				u->order_state = 7;
			}
		} else if (u->order_state == 7) {
			if (is_at_next_target_waypoint_or_within_attack_angle(u)) {
				u->main_order_timer = 30 + (lcg_rand(10) & 63);
				sprite_run_anim(u->sprite, iscript_anims::AlmostBuilt);
				u->order_state = 8;
			}
		} else if (u->order_state == 8) {
			if (u->main_order_timer == 0) {
				sprite_run_anim(u->sprite, iscript_anims::GndAttkToIdle);
				u->order_state = 4;
			}
		}

		if (build) {
			resume_building_unit(target, false);
			if (u_completed(target)) {
				done();
			}
		}

	}

void state_functions::order_Repair(unit_t* u) {
		if (!ut_worker(u)) error("order_Repair: unit is not a worker");
		unit_t* target = u->order_target.unit;
		if (!target || target->hp >= target->unit_type->hitpoints || target->stasis_timer || u_loaded(target) || !ut_mechanical(target) || !u_completed(target)) {
			sprite_run_anim(u->sprite, iscript_anims::WalkingToIdle);
			order_done(u);
			if (target && !u_loaded(target)) target->connected_unit = nullptr;
			return;
		}
		if (unit_race(target) != race_t::terran) {
			sprite_run_anim(u->sprite, iscript_anims::WalkingToIdle);
			order_done(u);
			return;
		}

		int mineral_cost;
		int gas_cost;
		int time_cost;
		auto calc_repair_costs = [&]() {
			int target_mineral_cost = target->unit_type->mineral_cost;
			int target_gas_cost = target->unit_type->gas_cost;
			int lowest_cost = target_gas_cost == 0 ? target_mineral_cost : std::min(target_mineral_cost, target_gas_cost);
			if (lowest_cost) {
				auto target_max_hp = target->unit_type->hitpoints;
				auto hp_construction_rate = target->hp_construction_rate;
				if (st.cheat_operation_cwal) hp_construction_rate *= 16;
				time_cost = target_max_hp.raw_value * 3 / (lowest_cost * hp_construction_rate.raw_value);
				if (time_cost) {
					if (lowest_cost == target_mineral_cost) {
						mineral_cost = 1;
						gas_cost = target_gas_cost / target_mineral_cost;
					} else {
						mineral_cost = target_mineral_cost / target_gas_cost;
						gas_cost = 1;
					}
				} else {
					if (target_mineral_cost) {
						mineral_cost = target_mineral_cost * hp_construction_rate.raw_value / (target_max_hp.raw_value * 3);
						if (mineral_cost == 0) mineral_cost = 1;
					} else mineral_cost = 0;
					if (target_gas_cost) {
						gas_cost = target_gas_cost * hp_construction_rate.raw_value / (target_max_hp.raw_value * 3);
						if (gas_cost == 0) gas_cost = 1;
					} else gas_cost = 0;
					time_cost = 1;
				}
			} else {
				mineral_cost = 0;
				gas_cost = 0;
				time_cost = 0xffff;
			}
		};
		auto repair = [&]() {
			if (u->worker.repair_timer == 0) {
				calc_repair_costs();
				if (st.current_minerals[u->owner] >= mineral_cost && st.current_gas[u->owner] >= gas_cost) {
					u->worker.repair_timer = time_cost;
					st.current_minerals[u->owner] -= mineral_cost;
					st.current_gas[u->owner] -= gas_cost;
				} else {
					// todo: callback for error/sound
					sprite_run_anim(u->sprite, iscript_anims::WalkingToIdle);
					order_done(u);
					return;
				}
			} else --u->worker.repair_timer;
			if (st.cheat_operation_cwal) set_unit_hp(target, target->hp + target->hp_construction_rate * 16);
			else set_unit_hp(target, target->hp + target->hp_construction_rate);
			if (target->hp >= target->unit_type->hitpoints) {
				sprite_run_anim(u->sprite, iscript_anims::WalkingToIdle);
				order_done(u);
				if (target && !u_loaded(target)) target->connected_unit = nullptr;
			}
		};

		if (u->order_state == 0 || u->order_state == 1) {
			if (u->order_state == 0) {
				// todo: callback for error/sound if not enough resources
				u->worker.repair_timer = 0;
				u->order_state = 1;
			}
			if (u_completed(target)) {
				move_to_target_reset(u, target);
				u->order_target.pos = target->sprite->position;
				u->order_state = 6;
			} else {
				set_unit_order(u, get_order_type(Orders::ConstructingBuilding), target);
			}
		} else if (u->order_state == 6) {
			if (!unit_is_at_move_target(u)) {
				try_follow_unit(u, target);
			} else {
				if (unit_target_in_range(u, target, 5)) {
					set_next_target_waypoint(u, target->sprite->position);
					u->order_target.pos = target->sprite->position;
					u->order_state = 7;
					repair();
				} else {
					u->order_state = 1;
				}
			}
		} else if (u->order_state == 7) {
			if (unit_target_in_range(u, target, 5)) {
				set_next_target_waypoint(u, target->sprite->position);
				u->order_target.pos = target->sprite->position;
				if (is_at_next_target_waypoint_or_within_attack_angle(u)) {
					sprite_run_anim(u->sprite, iscript_anims::AlmostBuilt);
					u->order_state = 8;
				}
				repair();
			} else {
				u->order_state = 1;
			}
		} else if (u->order_state == 8) {
			set_next_target_waypoint(u, target->sprite->position);
			u->order_target.pos = target->sprite->position;
			if (!unit_target_in_range(u, target, 5) || target->order_type->id == Orders::LiftingOff) {
				sprite_run_anim(u->sprite, iscript_anims::GndAttkToIdle);
				u->order_state = 1;
			}
			repair();
		} else repair();
	}

void state_functions::order_BuildingLand(unit_t* u) {
		if (u_grounded_building(u)) {
			set_unit_order(u, get_order_type(Orders::BuildingLiftoff), u->order_target.pos);
			set_queued_order(u, false, get_order_type(Orders::BuildingLand), u->order_target.pos);
		} else {
			if (u->order_state == 0) {
				xy pos = u->order_target.pos - xy(0, u->sprite->images.back().offset.y);
				set_unit_move_target(u, pos);
				set_next_target_waypoint(u, pos);
				u->order_state = 1;
			} else if (u->order_state == 1) {
				if (unit_is_at_move_target(u)) {
					if (!can_place_building(u, u->owner, u->unit_type, u->order_target.pos, true, false)) {
						// todo: callback for error/sound
						if (!u->order_queue.empty() && u->order_queue.front().order_type->id == Orders::PlaceAddon) {
							remove_queued_order(u, &u->order_queue.front());
						}
						order_done(u);
					} else {
						set_unit_tiles_occupied(u, u->order_target.pos);
						u->building.is_landing = true;
						set_unit_move_target(u, u->order_target.pos);
						set_next_target_waypoint(u, u->order_target.pos);
						if (u->sprite->images.back().modifier == 10) {
							u->sprite->images.back().frozen_y_value = get_image_map_position(&u->sprite->images.back()).y;
							u->sprite->images.back().flags |= image_t::flag_y_frozen;
						}
						u_set_status_flag(u, unit_t::status_flag_order_not_interruptible);
						u->flingy_top_speed = fp8::integer(1);
						set_next_speed(u, fp8::integer(1));
						u->order_state = 2;
					}
				}
			} else if (u->order_state == 2) {
				if (u->position == u->next_target_waypoint || u->next_velocity_direction == xy_direction(u->next_target_waypoint - u->sprite->position)) {
					sprite_run_anim(u->sprite, iscript_anims::Landing);
					u->order_state = 3;
				}
			}
			if (u->order_state == 3) {
				if (u->order_signal & 0x10 && unit_is_at_move_target(u)) {
					u->order_signal &= ~0x10;
					unit_finder_remove(u);
					if (u_flying(u)) decrement_repulse_field(u);
					u_unset_status_flag(u, unit_t::status_flag_flying);
					u_unset_status_flag(u, unit_t::status_flag_can_turn);
					u_unset_status_flag(u, unit_t::status_flag_can_move);
					u_set_status_flag(u, unit_t::status_flag_grounded_building);
					u->sprite->elevation_level = 4;
					reset_movement_state(u);
					move_unit(u, u->order_target.pos);
					unit_finder_insert(u);
					check_unit_collision(u);
					u->sprite->images.back().offset.y = 0;
					if (u->sprite->images.back().modifier == 10) u->sprite->images.back().flags &= ~image_t::flag_y_frozen;
					if (u->sprite->main_image->image_type->landing_dust_filename_index) {
						create_dust_sprite(u->sprite, SpriteTypes::SPRITEID_Building_Landing_Dust_Type1, 3, 0, 8, false);
						create_dust_sprite(u->sprite, SpriteTypes::SPRITEID_Building_Landing_Dust_Type1, 3, 16, 24, true);
					}
					u->building.is_landing = false;
					for (unit_t* n : find_units_noexpand(unit_sprite_inner_bounding_box(u))) {
						if (n == u) continue;
						if (unit_target_is_enemy(n, u)) continue;
						if ((!unit_can_move(n) && unit_can_attack(n)) || u_burrowed(n)) kill_unit(n);
					}
					if (!u->order_queue.empty()) {
						auto* o = &u->order_queue.front();
						if (o->order_type->id == Orders::Move || o->order_type->id == Orders::Follow) {
							queue_order_front(u, get_order_type(Orders::BuildingLiftoff), {});
						} else {
							while (!u->order_queue.empty() && u->order_queue.back().order_type->id != Orders::PlaceAddon) {
								remove_queued_order(u, &u->order_queue.back());
							}
							if (u->order_queue.empty()) set_unit_order(u, u->unit_type->return_to_idle);
						}
					}
					for (unit_t* n : find_units_noexpand(unit_sprite_inner_bounding_box(u))) {
						if (n == u) continue;
						if (u_grounded_building(n) || !unit_can_move(n)) {
							if (unit_can_attack(n) && n->order_type->id != Orders::Die) {
								set_unit_order(u, get_order_type(Orders::BuildingLiftoff));
								set_queued_order(u, false, u->unit_type->return_to_idle, {});
								break;
							}
						}
					}
					u_unset_status_flag(u, unit_t::status_flag_order_not_interruptible);
					order_done(u);
					find_and_connect_addon(u);
				}
			}
		}
	}

void state_functions::order_SpiderMine(unit_t* u) {
		if (u->order_state == 0) {
			u->ground_weapon_cooldown = 60;
			u->order_state = 1;
		}
		if (u->order_state == 1) {
			if (u->ground_weapon_cooldown == 0) {
				sprite_run_anim(u->sprite, iscript_anims::Burrow);
				u_set_status_flag(u, unit_t::status_flag_no_collide);
				u->order_state = 2;
			}
		}
		if (u->order_state == 2) {
			if (u->order_signal & 4) {
				u->order_signal &= ~4;
				if (!u_hallucination(u)) {
					set_unit_burrowed(u);
					set_unit_cloaked(u);
					set_sprite_cloak_modifier(u->sprite, true, true, true, 0, 0);
					u_set_status_flag(u, unit_t::status_flag_cloaked);
					u_set_status_flag(u, unit_t::status_flag_requires_detector);
					u->detected_flags = 0x80000000;
					u->secondary_order_timer = 0;
					set_secondary_order(u, get_order_type(Orders::Cloak));
				}
				u->order_state = 3;
			}
		}
		if (u->order_state == 3) {
			if (!u_cannot_attack(u)) {
				int range = 32 * unit_target_acquisition_range(u);
				unit_t* target = find_nearest_unit(u, square_at(u->sprite->position, range), [&](unit_t* target) {
					if (target == u) return false;
					if (!unit_target_is_enemy(u, target)) return false;
					if (u_invincible(target)) return false;
					if (u_grounded_building(target)) return false;
					if (u_flying(target)) return false;
					if (target->unit_type->unknown1 == 0xc1) return false; // hovering?
					return true;
				});
				if (target) {
					u->order_target.unit = target;
					sprite_run_anim(u->sprite, iscript_anims::UnBurrow);
					u->sprite->flags &= ~0x40;
					set_secondary_order(u, get_order_type(Orders::Nothing));
					u->order_state = 4;
				}
			}
		}
		unit_t* target = u->order_target.unit;
		if (u->order_state == 4) {
			if (u->order_signal & 4) {
				u->order_signal &= ~4;
				u->sprite->elevation_level = u->unit_type->elevation_level;
				u_unset_status_flag(u, unit_t::status_flag_no_collide);
				if (target) {
					crappy_move_to_target(u, target);
					u->order_state = 5;
				} else {
					u->order_state = 1;
				}
			}
		} else if (u->order_state == 5) {
			reset_movement_state(u);
			u_unset_status_flag(u, unit_t::status_flag_passively_cloaked);
			u_unset_status_flag(u, unit_t::status_flag_burrowed);
			u->sprite->sprite_type = u->unit_type->flingy->sprite;
			if (target && unit_target_in_range(u, target, 576)) {
				crappy_move_to_target(u, target);
				if (unit_target_in_range(u, target, 30)) {
					u->order_target.pos = u->sprite->position;
					u->order_target.unit = nullptr;
					sprite_run_anim(u->sprite, iscript_anims::SpecialState1);
					u->order_state = 6;
				} else if (unit_is_at_move_target(u) && u_immovable(u)) {
					stop_unit(u);
					u->order_state = 1;
				}
			} else {
				stop_unit(u);
				u->order_state = 1;
			}
		}
		if (u->order_state == 6) {
			if (u->order_signal & 1) kill_unit(u);
		}
	}

void state_functions::order_Spell(unit_t* u) {
		unit_t* target = u->order_target.unit;
		if (u->order_state == 2) {
			if (u->order_signal & 2) {
				u->order_signal &= ~2;
				order_done(u);
			} else {
				if (target) {
					u->order_target.pos = target->sprite->position;
					set_next_target_waypoint(u, target->sprite->position);
				}
			}
			return;
		}
		if (!spell_order_valid(u)) {
			// todo: callback for error
			stop_unit(u);
			order_done(u);
			return;
		}
		auto* tech = u->order_type->tech_type == TechTypes::None ? nullptr : get_tech_type(u->order_type->tech_type);
		if (tech && u->energy < fp8::integer(tech->energy_cost)) {
			// todo: callback for error
			order_done(u);
			return;
		}
		auto* weapon = get_weapon_type(u->order_type->weapon);
		if (target) u->order_target.pos = target->sprite->position;
		set_next_target_waypoint(u, u->order_target.pos);
		auto is_in_range = [&]() {
			if (!unit_can_see_order_target(u)) return false;
			if (target) {
				int range = weapon_max_range(u, weapon);
				range += unit_target_movement_range(u, target);
				return unit_target_in_range(u, target, range);
			} else {
				int range = weapon_max_range(u, weapon);
				range += unit_halt_distance(u).integer_part();
				return xy_length(to_xy_fp8(u->order_target.pos) - u->exact_position).integer_part() <= range;
			 }
		};
		if (is_in_range()) {
			if (!u_movement_flag(u, 4)) stop_unit(u);
			if (u->spell_cooldown == 0 && unit_can_fire_weapon(u, weapon) && !u_movement_flag(u, 2) && unit_is_at_move_target(u)) {
				if (tech) u->energy -= fp8::integer(tech->energy_cost);
				u->spell_cooldown = get_modified_weapon_cooldown(u, weapon) + (lcg_rand(49) & 3) - 1;
				u_set_movement_flag(u, 8);
				u->order_signal &= ~2;
				sprite_run_anim(u->sprite, u->order_type->animation);
				u->order_state = 2;
			}
		} else {
			if (target) {
				if (u->order_state == 0) move_to_target(u, target);
				else try_follow_unit(u, target);
			} else {
				if (u->move_target_timer == 0) {
					set_unit_move_target(u, u->order_target.pos);
				}
			}
			set_next_target_waypoint(u, u->order_target.pos);
			if (unit_is_at_move_target(u) && u_immovable(u)) {
				order_done(u);
				return;
			}
		}
		if (u->order_state == 0) u->order_state = 1;
	}

void state_functions::order_DroneLand(unit_t* u) {
		if (u->build_queue.empty()) error("order_DroneLand: empty build queue");
		const unit_type_t* build_type = u->build_queue.front();
		if (u->order_state == 0) {
			xy pos = u->order_target.pos - xy(0, 7);
			set_unit_move_target(u, pos);
			set_next_target_waypoint(u, pos);
			u->order_state = 1;
		} else if (u->order_state == 1) {
			if (unit_is_at_move_target(u)) {
				bool success = false;
				if (!u_immovable(u)) {
					success = can_place_building(u, u->owner, build_type, u->order_target.pos, true, true);
					if (success && unit_is(build_type, UnitTypes::Zerg_Extractor)) {
						const unit_t* gas = get_building_at_center_position(u->order_target.pos, get_unit_type(UnitTypes::Resource_Vespene_Geyser));
						if (gas && unit_target_in_range(u, gas, 32)) {
							u_unset_status_flag(u, unit_t::status_flag_ground_unit);
							u->sprite->elevation_level = u->unit_type->elevation_level + 1;
							set_queued_order(u, false, get_order_type(Orders::ResetCollision), {});
							set_queued_order(u, false, u->unit_type->return_to_idle, {});
							set_unit_move_target(u, u->order_target.pos);
							set_next_target_waypoint(u, u->order_target.pos);
							u_set_status_flag(u, unit_t::status_flag_order_not_interruptible);
							u->order_state = 2;
							return;
						}
					}
				}
				if (success) {
					if (xy_length(to_xy_fp8(u->order_target.pos) - u->exact_position).integer_part() <= 128) {
						if (u->sprite->images.back().modifier == 10) {
							u->sprite->images.back().frozen_y_value = get_image_map_position(&u->sprite->images.back()).y;
							u->sprite->images.back().flags |= image_t::flag_y_frozen;
						}
						set_unit_move_target(u, u->order_target.pos);
						set_next_target_waypoint(u, u->order_target.pos);
						u_set_status_flag(u, unit_t::status_flag_order_not_interruptible);
						u->order_state = 2;
					} else success = false;
				}
				if (!success) {
					// todo: callback for sound
					remove_one_order(u, get_order_type(Orders::DroneBuild));
					set_unit_order(u, u->unit_type->return_to_idle);
				}
			}
		} else if (u->order_state == 2) {
			if (unit_is_at_move_target(u)) {
				if (u->sprite->images.back().modifier == 10) {
					u->sprite->images.back().offset.y = 0;
					u->sprite->images.back().flags &= ~image_t::flag_y_frozen;
				}
				if (!u_immovable(u)) {
					if (!u->order_queue.empty() && u->order_queue.front().order_type->id == Orders::DroneBuild) {
						move_unit(u, u->order_target.pos);
					} else {
						if (u->sprite->images.back().modifier == 10) u->sprite->images.back().offset.y = 7;
						queue_order_front(u, get_order_type(Orders::ResetCollision), {});
					}
				} else {
					// todo: callback for sound
					remove_one_order(u, get_order_type(Orders::DroneBuild));
					if (u->sprite->images.back().modifier == 10) u->sprite->images.back().offset.y = 7;
					queue_order_front(u, get_order_type(Orders::ResetCollision), {});
				}
				u_unset_status_flag(u, unit_t::status_flag_order_not_interruptible);
				order_done(u);
			}
		}
	}

void state_functions::order_CastRecall(unit_t* u) {
		if (u->order_state == 0) {
			if (u->energy < fp8::integer(get_tech_type(TechTypes::Recall)->energy_cost)) {
				// todo: callback for error message/sound?
				order_done(u);
				return;
			}
			u->energy -= fp8::integer(get_tech_type(TechTypes::Recall)->energy_cost);
			if (u->order_target.unit) u->order_target.pos = u->order_target.unit->sprite->position;
			thingy_t* t = create_thingy(get_sprite_type(SpriteTypes::SPRITEID_Recall_Field), u->order_target.pos, 0);
			if (t) {
				t->sprite->elevation_level = u->sprite->elevation_level + 1;
				if (!us_hidden(t)) set_sprite_visibility(t->sprite, tile_visibility(t->sprite->position));
			}
			play_sound(550 + lcg_rand(17) % 2, u->order_target.pos);
			u->main_order_timer = 22;
			u->order_state = 1;
		} else if (u->order_state == 1 && u->main_order_timer == 0) {
			int n_recalled = 0;
			a_vector<unit_t*> targets;
			for (unit_t* target : find_units_noexpand(square_at(u->order_target.pos, 64))) {
				if (target == u) continue;
				if (target->owner != u->owner) continue;
				if (us_hidden(target)) continue;
				if (ut_building(target)) continue;
				if (u_invincible(target)) continue;
				if (u_hallucination(target)) continue;
				if (u_burrowed(target)) continue;
				if (unit_is(target, UnitTypes::Zerg_Larva)) continue;
				if (unit_is(target, UnitTypes::Zerg_Egg)) continue;
				if (unit_is(target, UnitTypes::Zerg_Lurker_Egg)) continue;

				targets.push_back(target);
			}
			for (unit_t* target : targets) {

				xy target_pos = target->sprite->position;
				move_unit(target, u->sprite->position);
				auto r = find_unit_placement(target, u->sprite->position, false);
				if (!r.first) {
					move_unit(target, target_pos);
					continue;
				}

				for (unit_t* n : ptr(st.visible_units)) {
					remove_target_references(n, target);
				}
				for (bullet_t* n : ptr(st.active_bullets)) {
					remove_target_references(n, target);
				}
				unit_finder_remove(target);
				if (u_grounded_building(target)) set_unit_tiles_unoccupied(target, target->sprite->position);
				if (u_flying(target)) decrement_repulse_field(target);
				reset_movement_state(target);

				move_unit(target, r.second);
				refresh_unit_position(target);
				if (!unit_is(target, UnitTypes::Zerg_Cocoon)) set_unit_order(target, target->unit_type->return_to_idle);
				thingy_t* t = create_thingy(get_sprite_type(SpriteTypes::SPRITEID_Recall_Field), r.second, 0);
				if (t) {
					t->sprite->elevation_level = target->sprite->elevation_level + 1;
					if (!us_hidden(t)) set_sprite_visibility(t->sprite, tile_visibility(t->sprite->position));
				}
				if (unit_is_ghost(target) && target->connected_unit && unit_is(target->connected_unit, UnitTypes::Terran_Nuclear_Missile)) {
					target->connected_unit->connected_unit = nullptr;
					target->connected_unit = nullptr;
				}
				++n_recalled;
			}
			if (n_recalled) {
				play_sound(552 + lcg_rand(18) % 2, u);
			}
			order_done(u);
		}
	}

void state_functions::order_InterceptorAttack(unit_t* u) {
		if (!unit_is_fighter(u)) error("order_InterceptorAttack: unit is not a fighter");
		unit_t* parent = u->fighter.parent;
		if (parent && u->shield_points < fp8::integer(u->unit_type->shield_points) / 4) {
			set_unit_order(u, get_order_type(Orders::InterceptorReturn));
			return;
		}
		unit_t* target = u->order_target.unit;
		if (!target || u_invincible(target)) {
			if (!unit_autoattack(u)) {
				set_unit_order(u, get_order_type(Orders::InterceptorReturn));
				return;
			}
			target = u->order_target.unit;
		}
		u->order_target.pos = target->sprite->position;
		if (parent) {
			int range = 32 * (unit_target_acquisition_range(parent) + 2);
			if (!unit_target_in_range(parent, target, range + unit_target_movement_range(parent, target))) {
				set_unit_order(u, get_order_type(Orders::InterceptorReturn));
				return;
			}
		}

		auto set_interceptor_move_target = [&](int mult) {
			int x = lcg_rand(11, -127, 128) * mult;
			int y = lcg_rand(11, -127, 128) * mult;
			xy pos = u->order_target.pos + xy(x, y);
			auto dims = u->unit_type->dimensions;
			if (pos.x < dims.from.x || pos.x >= (int)game_st.map_width - dims.to.x) pos.x = u->order_target.pos.x - x;
			if (pos.y < dims.from.y || pos.y >= (int)game_st.map_height - dims.to.y) pos.y = u->order_target.pos.y - y;
			pos = restrict_move_target_to_valid_bounds(u, pos);
			set_unit_move_target(u, pos);
			set_next_target_waypoint(u, pos);
		};

		if (u->order_state == 0) {
			if (!parent) {
				kill_unit(u);
				return;
			}
			play_sound(616, u);
			set_interceptor_move_target(3);
			u->main_order_timer = 15;
			u->order_state = 1;
		} else if (u->order_state == 1) {
			if (u->main_order_timer == 0) {
				u->sprite->elevation_level += 2;
				u->order_state = 3;
			}
		}
		if (u->order_state == 3) {
			if (unit_target_in_weapon_movement_range(u, target)) attack_unit_fire_weapon(u);
			if (unit_target_in_range(u, target, 50 + unit_target_movement_range(u, target))) {
				set_interceptor_move_target(1);
				u->order_state = 4;
			} else {
				set_unit_move_target(u, u->order_target.pos);
				set_next_target_waypoint(u, u->order_target.pos);
			}
		} else if (u->order_state == 4) {
			if (xy_length(to_xy_fp8(u->move_target.pos) - u->exact_position).integer_part() <= 50) {
				set_interceptor_move_target(2);
				u->order_state = 5;
			}
		} else if (u->order_state == 5) {
			if (xy_length(to_xy_fp8(u->move_target.pos) - u->exact_position).integer_part() <= 50) {
				set_unit_move_target(u, u->order_target.pos);
				set_next_target_waypoint(u, u->order_target.pos);
				u->order_state = 3;
			}
		}
	}

void state_functions::execute_main_order(unit_t* u) {
		switch (u->order_type->id) {
		case Orders::Die:
			order_Die(u);
			return;
		case Orders::IncompleteWarping:
			order_IncompleteWarping(u);
			return;
		case Orders::NukeTrack:
			order_NukeTrack(u);
			return;
		case Orders::WarpIn:
			error("WarpIn");
			return;
		default:
			break;
		}

		if (unit_is_disabled(u) || (!u_can_move(u) && u_cannot_attack(u))) {
			if (u->main_order_timer == 0) u->main_order_timer = 15;
			if (unit_is_disabled(u)) return;
		}

		switch (u->order_type->id) {
		case Orders::TurretGuard:
			order_TurretGuard(u);
			break;
		case Orders::TurretAttack:
			order_TurretAttack(u);
			break;
		case Orders::DroneBuild:
			order_DroneBuild(u);
			break;
		case Orders::PlaceBuilding:
			order_PlaceBuilding(u);
			break;
		case Orders::PlaceProtossBuilding:
			order_PlaceProtossBuilding(u);
			break;
		case Orders::ConstructingBuilding:
			order_ConstructingBuilding(u);
			break;
		case Orders::Repair:
			order_Repair(u);
			break;
		case Orders::ZergBirth:
			order_ZergBirth(u);
			break;
		case Orders::ZergUnitMorph:
			order_ZergUnitMorph(u);
			break;
		case Orders::IncompleteBuilding:
			order_IncompleteBuilding(u);
			break;
		case Orders::IncompleteMorphing:
			order_IncompleteMorphing(u);
			break;
		case Orders::ScarabAttack:
			order_ScarabAttack(u);
			break;
		case Orders::RechargeShieldsUnit:
			order_RechargeShieldsUnit(u);
			break;
		case Orders::BuildingLand:
			order_BuildingLand(u);
			break;
		case Orders::BuildingLiftoff:
			order_BuildingLiftoff(u);
			break;
		case Orders::ResearchTech:
			order_ResearchTech(u);
			break;
		case Orders::Upgrade:
			order_Upgrade(u);
			break;
		case Orders::GatheringInterrupted:
			order_GatheringInterrupted(u);
			break;
		case Orders::GatherWaitInterrupted:
			order_GatherWaitInterrupted(u);
			break;
		case Orders::RechargeShieldsUnitRemoveOverlay:
			order_RechargeShieldsUnitRemoveOverlay(u);
			break;
		case Orders::Sieging:
			order_Sieging(u);
			break;
		case Orders::Unsieging:
			order_Unsieging(u);
			break;
		case Orders::ArchonWarp:
			order_ArchonWarp(u);
			break;
		case Orders::CompletingArchonSummon:
			order_CompletingArchonSummon(u);
			break;
		case Orders::NukeTrain:
			order_NukeTrain(u);
			break;
		case Orders::InitializeArbiter:
			order_InitializeArbiter(u);
			break;
		case Orders::ResetCollision:
			order_ResetCollision(u);
			break;
		case Orders::ResetHarvestCollision:
			order_ResetHarvestCollision(u);
			break;
		case Orders::CTFCOP2:
			error("CTFCOP2");
			break;
		case Orders::SelfDestructing:
			order_SelfDestructing(u);
			break;
		case Orders::Critter:
			order_Critter(u);
			break;
		case Orders::MedicHeal:
			order_MedicHeal(u);
			break;
		case Orders::HealMove:
			order_HealMove(u);
			break;
		case Orders::MedicHoldPosition:
			order_MedicHoldPosition(u);
			break;
		case Orders::MedicHealToIdle:
			order_MedicHealToIdle(u);
			break;
		case Orders::DarkArchonMeld:
			order_DarkArchonMeld(u);
			break;
		default:
			break;
		}
		if (u->order_process_timer) {
			--u->order_process_timer;
			return;
		}
		u->order_process_timer = 8;
		switch (u->order_type->id) {
		case Orders::Stop:
			order_Stop(u);
			break;
		case Orders::Guard:
			order_Guard(u);
			break;
		case Orders::PlayerGuard:
			order_PlayerGuard(u);
			break;
		case Orders::BunkerGuard:
			error("BunkerGuard");
			break;
		case Orders::Move:
			order_Move(u);
			break;
		case Orders::ReaverStop:
			order_ReaverStop(u);
			break;
		case Orders::MoveToAttack:
			order_MoveToTargetOrder(u);
			break;
		case Orders::AttackUnit:
			order_AttackUnit(u);
			break;
		case Orders::AttackFixedRange:
			order_AttackFixedRange(u);
			break;
		case Orders::Hover:
			error("Hover");
			break;
		case Orders::AttackMove:
			order_AttackMove(u);
			break;
		case Orders::InfestedCommandCenter:
			order_InfestedCommandCenter(u);
			break;
		case Orders::UnusedNothing:
			error("UnusedNothing");
			break;
		case Orders::UnusedPowerup:
			error("UnusedPowerup");
			break;
		case Orders::TowerGuard:
			order_TowerGuard(u);
			break;
		case Orders::TowerAttack:
			order_TowerAttack(u);
			break;
		case Orders::SpiderMine:
			order_SpiderMine(u);
			break;
		case Orders::StayInRange:
			order_StayInRange(u);
			break;
		case Orders::Nothing:
			order_Nothing(u);
			break;
		case Orders::DroneStartBuild:
			order_DroneStartBuild(u);
			break;
		case Orders::CastInfestation:
			order_CastInfestation(u);
			break;
		case Orders::MoveToInfest:
			order_MoveToTargetOrder(u);
			break;
		case Orders::InfestingCommandCenter:
			order_InfestingCommandCenter(u);
			break;
		case Orders::MoveToRepair:
			order_MoveToTargetOrder(u);
			break;
		case Orders::PlaceAddon:
			order_PlaceAddon(u);
			break;
		case Orders::ZergBuildingMorph:
			order_ZergBuildingMorph(u);
			break;
		case Orders::BuildNydusExit:
			order_BuildNydusExit(u);
			break;
		case Orders::EnterNydusCanal:
			order_EnterNydusCanal(u);
			break;
		case Orders::IncompleteWarping:
			error("IncompleteWarping");
			break;
		case Orders::Follow:
			order_Follow(u);
			break;
		case Orders::Carrier:
			order_Carrier(u);
			break;
		case Orders::ReaverCarrierMove:
			order_Move(u);
			break;
		case Orders::CarrierStop:
			order_CarrierStop(u);
			break;
		case Orders::CarrierAttack:
			order_CarrierAttack(u);
			break;
		case Orders::CarrierMoveToAttack:
			order_MoveToTargetOrder(u);
			break;
		case Orders::CarrierIgnore2:
			error("CarrierIgnore2");
			break;
		case Orders::CarrierFight:
			order_Carrier(u);
			break;
		case Orders::CarrierHoldPosition:
			order_Carrier(u);
			break;
		case Orders::Reaver:
			order_Reaver(u);
			break;
		case Orders::ReaverAttack:
			order_ReaverAttack(u);
			break;
		case Orders::ReaverMoveToAttack:
			order_MoveToTargetOrder(u);
			break;
		case Orders::ReaverFight:
			order_Reaver(u);
			break;
		case Orders::ReaverHoldPosition:
			order_Reaver(u);
			break;
		case Orders::InterceptorAttack:
			order_InterceptorAttack(u);
			break;
		case Orders::RechargeShieldsBattery:
			order_RechargeShieldsBattery(u);
			break;
		case Orders::InterceptorReturn:
			order_InterceptorReturn(u);
			break;
		case Orders::DroneLand:
			order_DroneLand(u);
			break;
		case Orders::DroneLiftOff:
			error("DroneLiftOff");
			break;
		case Orders::LiftingOff:
			order_LiftingOff(u);
			break;
		case Orders::Larva:
			order_Larva(u);
			break;
		case Orders::Harvest1:
			order_MoveToGas(u);
			break;
		case Orders::Harvest2:
			order_MoveToTargetOrder(u);
			break;
		case Orders::MoveToGas:
			order_MoveToGas(u);
			break;
		case Orders::WaitForGas:
			order_WaitForGas(u);
			break;
		case Orders::HarvestGas:
			order_HarvestGas(u);
			break;
		case Orders::ReturnGas:
			order_ReturnGas(u);
			break;
		case Orders::MoveToMinerals:
			order_MoveToMinerals(u);
			break;
		case Orders::WaitForMinerals:
			order_WaitForMinerals(u);
			break;
		case Orders::MiningMinerals:
			order_MiningMinerals(u);
			break;
		case Orders::ReturnMinerals:
			order_ReturnMinerals(u);
			break;
		case Orders::EnterTransport:
			order_EnterTransport(u);
			break;
		case Orders::PickupIdle:
			order_PickupIdle(u);
			break;
		case Orders::PickupTransport:
			order_PickupTransport(u);
			break;
		case Orders::PickupBunker:
			order_PickupBunker(u);
			break;
		case Orders::Pickup4:
			error("Pickup4");
			break;
		case Orders::WatchTarget:
			order_WatchTarget(u);
			break;
		case Orders::InitCreepGrowth:
			order_InitCreepGrowth(u);
			break;
		case Orders::HoldPosition:
			order_HoldPosition(u);
			break;
		case Orders::QueenHoldPosition:
			order_QueenHoldPosition(u);
			break;
		case Orders::Unload:
			order_Unload(u);
			break;
		case Orders::MoveUnload:
			order_MoveUnload(u);
			break;
		case Orders::FireYamatoGun:
			order_Spell(u);
			break;
		case Orders::MoveToFireYamatoGun:
			order_MoveToTargetOrder(u);
			break;
		case Orders::CastLockdown:
			order_Spell(u);
			break;
		case Orders::Burrowing:
			order_Burrowing(u);
			break;
		case Orders::Burrowed:
			order_Burrowed(u);
			break;
		case Orders::Unburrowing:
			order_Unburrowing(u);
			break;
		case Orders::CastDarkSwarm:
			order_Spell(u);
			break;
		case Orders::CastParasite:
			order_Spell(u);
			break;
		case Orders::CastSpawnBroodlings:
			order_Spell(u);
			break;
		case Orders::CastEMPShockwave:
			order_Spell(u);
			break;
		case Orders::NukeLaunch:
			order_NukeLaunch(u);
			break;
		case Orders::NukePaint:
			order_NukePaint(u);
			break;
		case Orders::NukeUnit:
			order_NukeUnit(u);
			break;
		case Orders::CastNuclearStrike:
			order_CastNuclearStrike(u);
			break;
		case Orders::PlaceMine:
			order_PlaceMine(u);
			break;
		case Orders::RightClickAction:
			order_RightClickAction(u);
			break;
		case Orders::SuicideUnit:
			order_SuicideUnit(u);
			break;
		case Orders::SuicideLocation:
			order_SuicideLocation(u);
			break;
		case Orders::SuicideHoldPosition:
			order_SuicideHoldPosition(u);
			break;
		case Orders::CastRecall:
			order_CastRecall(u);
			break;
		case Orders::Teleport:
			error("Teleport");
			break;
		case Orders::CastScannerSweep:
			order_CastScannerSweep(u);
			break;
		case Orders::Scanner:
			order_Scanner(u);
			break;
		case Orders::CastDefensiveMatrix:
			order_CastDefensiveMatrix(u);
			break;
		case Orders::CastPsionicStorm:
			order_Spell(u);
			break;
		case Orders::CastIrradiate:
			order_Spell(u);
			break;
		case Orders::CastPlague:
			order_Spell(u);
			break;
		case Orders::CastConsume:
			order_Spell(u);
			break;
		case Orders::CastEnsnare:
			order_Spell(u);
			break;
		case Orders::CastStasisField:
			order_Spell(u);
			break;
		case Orders::CastHallucination:
			order_CastHallucination(u);
			break;
		case Orders::Patrol:
			order_Patrol(u);
			break;
		case Orders::CTFCOPInit:
			error("CTFCOPInit");
			break;
		case Orders::CTFCOP2:
			error("CTFCOP2");
			break;
		case Orders::ComputerAI:
			error("ComputerAI");
			break;
		case Orders::AtkMoveEP:
			error("AtkMoveEP");
			break;
		case Orders::HarassMove:
			error("HarassMove");
			break;
		case Orders::AIPatrol:
			error("AIPatrol");
			break;
		case Orders::GuardPost:
			error("GuardPost");
			break;
		case Orders::RescuePassive:
			error("RescuePassive");
			break;
		case Orders::Neutral:
			order_Neutral(u);
			break;
		case Orders::ComputerReturn:
			error("ComputerReturn");
			break;
		case Orders::InitializePsiProvider:
			order_InitializePsiProvider(u);
			break;
		case Orders::HiddenGun:
			error("HiddenGun");
			break;
		case Orders::OpenDoor:
			error("OpenDoor");
			break;
		case Orders::CloseDoor:
			error("CloseDoor");
			break;
		case Orders::HideTrap:
			error("HideTrap");
			break;
		case Orders::RevealTrap:
			error("RevealTrap");
			break;
		case Orders::EnableDoodad:
			error("EnableDoodad");
			break;
		case Orders::WarpIn:
			error("WarpIn");
			break;
		case Orders::MedicIdle:
			order_MedicIdle(u);
			break;
		case Orders::CastRestoration:
			order_Spell(u);
			break;
		case Orders::CastDisruptionWeb:
			order_Spell(u);
			break;
		case Orders::CastMindControl:
			order_CastMindControl(u);
			break;
		case Orders::CastFeedback:
			order_Feedback(u);
			break;
		case Orders::CastOpticalFlare:
			order_Spell(u);
			break;
		case Orders::CastMaelstrom:
			order_Spell(u);
			break;
		default:
			break;
		}
	}

void state_functions::update_current_speed_towards_waypoint(flingy_t* u) {
		if (u->flingy_movement_type == 0) {
			if (unit_is_at_move_target(u)) {
				if (u->next_speed < 192_fp8) {
					if (!u_movement_flag(u, 0x20) && !u_movement_flag(u, 0x10)) {
						u_unset_movement_flag(u, 4);
						set_current_speed(u, 0_fp8);
						return;
					}
				}
			}
		} else if (u->flingy_movement_type == 1) {
			if (unit_is_at_move_target(u)) {
				u_unset_movement_flag(u, 4);
				set_current_speed(u, 0_fp8);
				return;
			}
		} else if (u->flingy_movement_type == 2) {
			if (unit_is_at_move_target(u)) {
				u_unset_movement_flag(u, 4);
				set_current_speed(u, 0_fp8);
			} else {
				if (!u_movement_flag(u, 1)) {
					set_current_speed(u, u->next_speed);
				} else {
					auto heading_error = fp8::extend(u->heading - u->desired_velocity_direction).abs();
					if (heading_error >= 32_fp8) {
						if (u_movement_flag(u, 2)) {
							u_unset_movement_flag(u, 2);
							u_unset_movement_flag(u, 4);
							set_current_speed(u, 0_fp8);
						}
					} else {
						set_current_speed(u, u->next_speed);
					}
				}
			}
			return;
		}
		set_current_speed(u, u->next_speed);
		int d = xy_length(u->next_movement_waypoint - u->position);
		bool accelerate = false;
		if (u->current_velocity_direction == u->desired_velocity_direction) accelerate = true;
		else if (d >= 32) accelerate = true;
		else {
			fp8 turn_rate = u->flingy_turn_rate;
			fp8 diff = fp8::extend(u->desired_velocity_direction - u->current_velocity_direction).abs();

			unsigned int val = fp8::divide_multiply(diff * 2 + turn_rate - 1_fp8, turn_rate, u->next_speed).integer_part();
			if (val * 3 / 2 <= (unsigned int)d) accelerate = true;
		}
		if (accelerate) {
			if (u->flingy_movement_type == 0) {
				if (!u_movement_flag(u, 0x20) || u->next_movement_waypoint != u->move_target.pos) {
					if (!u_movement_flag(u, 0x10) || u_movement_flag(u, 0x40)) {
						fp8 remaining_d = xy_length(to_xy_fp8(u->next_movement_waypoint) - u->exact_position);
						if (unit_halt_distance(u) >= remaining_d) accelerate = false;
					}
				}
			}
		}
		fp8 speed = u->current_speed;
		if (accelerate) speed += u->flingy_acceleration;
		else speed -= u->flingy_acceleration;
		if (speed < 0_fp8) speed = 0_fp8;
		else if (speed > u->flingy_top_speed) speed = u->flingy_top_speed;
		set_current_speed(u, speed);
	}

bool state_functions::check_unit_movement_terrain_collision(unit_t* u, xy movement) {
		xy new_pos = u->sprite->position + movement;
		if (new_pos.x >= u->terrain_no_collision_bounds.from.x && new_pos.y >= u->terrain_no_collision_bounds.from.y) {
			if (new_pos.x <= u->terrain_no_collision_bounds.to.x && new_pos.y <= u->terrain_no_collision_bounds.to.y) return false;
		}
		xy pos = u->sprite->position;
		rect bounds = {pos - xy(128, 128), pos + xy(128, 128)};

		std::array<int, 4> inner;
		inner[0] = u->unit_type->dimensions.from.y;
		inner[1] = -u->unit_type->dimensions.to.x;
		inner[2] = -u->unit_type->dimensions.to.y;
		inner[3] = u->unit_type->dimensions.from.x;

		auto cmp_u = [&](int v, const regions_t::contour& c) {
			return v < c.v[0];
		};
		auto cmp_l = [&](const regions_t::contour& c, int v) {
			return c.v[0] < v;
		};

		auto& c0 = game_st.regions.contours[0];
		auto& c1 = game_st.regions.contours[1];
		auto& c2 = game_st.regions.contours[2];
		auto& c3 = game_st.regions.contours[3];

		auto i0 = std::upper_bound(c0.begin(), c0.end(), pos.y - inner[0], cmp_u);
		auto i1 = std::lower_bound(c1.begin(), c1.end(), pos.x - inner[1], cmp_l);
		auto i2 = std::lower_bound(c2.begin(), c2.end(), pos.y - inner[2], cmp_l);
		auto i3 = std::upper_bound(c3.begin(), c3.end(), pos.x - inner[3], cmp_u);

		auto expand = [&](regions_t::contour c) {
			c.v[0] += inner[c.dir];
			c.v[1] += inner[c.flags & 3];
			c.v[2] += inner[(c.flags >> 2) & 3];
			return c;
		};

		while (true) {
			bool done = true;
			if (i0 != c0.begin()) {
				done = false;
				--i0;
				auto c = expand(*i0);
				if (c.v[0] >= bounds.from.y) {
					if (c.v[2] >= bounds.from.x && c.v[1] <= bounds.to.x) {
						if (pos.x < c.v[1] && pos.y - c.v[0] < c.v[1] - pos.x) {
							bounds.to.x = c.v[1] - 1;
						} else if (pos.x > c.v[2] && pos.y - c.v[0] < pos.x - c.v[2]) {
							bounds.from.x = c.v[2] + 1;
						} else {
							bounds.from.y = c.v[0] + 1;
						}
					}
				} else {
					i0 = c0.begin();
				}
			}
			if (i1 != c1.end()) {
				done = false;
				auto c = expand(*i1);
				++i1;
				if (c.v[0] <= bounds.to.x) {
					if (c.v[2] >= bounds.from.y && c.v[1] <= bounds.to.y) {
						if (pos.y < c.v[1] && c.v[0] - pos.x < c.v[1] - pos.y) {
							bounds.to.y = c.v[1] - 1;
						} else if (pos.y > c.v[2] && c.v[0] - pos.x < pos.y - c.v[2]) {
							bounds.from.y = c.v[2] + 1;
						} else {
							bounds.to.x = c.v[0] - 1;
						}
					}
				} else {
					i1 = c1.end();
				}
			}
			if (i2 != c2.end()) {
				done = false;
				auto c = expand(*i2);
				++i2;
				if (c.v[0] <= bounds.to.y) {
					if (c.v[2] >= bounds.from.x && c.v[1] <= bounds.to.x) {
						if (pos.x < c.v[1] && c.v[0] - pos.y < c.v[1] - pos.x) {
							bounds.to.x = c.v[1] - 1;
						} else if (pos.x > c.v[2] && c.v[0] - pos.y < pos.x - c.v[2]) {
							bounds.from.x = c.v[2] + 1;
						} else {
							bounds.to.y = c.v[0] - 1;
						}
					}
				} else {
					i2 = c2.end();
				}
			}
			if (i3 != c3.begin()) {
				done = false;
				--i3;
				auto c = expand(*i3);
				if (c.v[0] >= bounds.from.x) {
					if (c.v[2] >= bounds.from.y && c.v[1] <= bounds.to.y) {
						if (pos.y < c.v[1] && pos.x - c.v[0] < c.v[1] - pos.y) {
							bounds.to.y = c.v[1] - 1;
						} else if (pos.y > c.v[2] && pos.x - c.v[0] < pos.y - c.v[2]) {
							bounds.from.y = c.v[2] + 1;
						} else {
							bounds.from.x = c.v[0] + 1;
						}
					}
				} else {
					i3 = c3.begin();
				}
			}
			if (done) break;
		}

		u->terrain_no_collision_bounds = bounds;
		if (new_pos.x >= u->terrain_no_collision_bounds.from.x && new_pos.y >= u->terrain_no_collision_bounds.from.y) {
			if (new_pos.x <= u->terrain_no_collision_bounds.to.x && new_pos.y <= u->terrain_no_collision_bounds.to.y) return false;
		}

		xy min_pos = pos;
		xy max_pos = new_pos;
		if (max_pos.x < min_pos.x) std::swap(min_pos.x, max_pos.x);
		if (max_pos.y < min_pos.y) std::swap(min_pos.y, max_pos.y);

		if (new_pos.y < pos.y) {
			for (auto i = std::upper_bound(c0.begin(), c0.end(), pos.y - inner[0], cmp_u); i != c0.begin();) {
				--i;
				auto c = expand(*i);
				if (c.v[0] < new_pos.y) break;
				if (c.v[1] <= max_pos.x && c.v[2] >= min_pos.x) {
					if (~c.flags & 0x30) return true;
					if (c.v[1] <= min_pos.x) return true;
					if (c.v[2] >= max_pos.x) return true;
				}
			}
		}
		if (new_pos.x > pos.x) {
			for (auto i = std::lower_bound(c1.begin(), c1.end(), pos.x - inner[1], cmp_l); i != c1.end(); ++i) {
				auto c = expand(*i);
				if (c.v[0] > new_pos.x) break;
				if (c.v[1] <= max_pos.y && c.v[2] >= min_pos.y) {
					if (~c.flags & 0x30) return true;
					if (c.v[1] <= min_pos.y) return true;
					if (c.v[2] >= max_pos.y) return true;
				}
			}
		}
		if (new_pos.y > pos.y) {
			for (auto i = std::lower_bound(c2.begin(), c2.end(), pos.y - inner[2], cmp_l); i != c2.end(); ++i) {
				auto c = expand(*i);
				if (c.v[0] > new_pos.y) break;
				if (c.v[1] <= max_pos.x && c.v[2] >= min_pos.x) {
					if (~c.flags & 0x30) return true;
					if (c.v[1] <= min_pos.x) return true;
					if (c.v[2] >= max_pos.x) return true;
				}
			}
		}
		if (new_pos.x < pos.x) {
			for (auto i = std::upper_bound(c3.begin(), c3.end(), pos.x - inner[3], cmp_u); i != c3.begin();) {
				--i;
				auto c = expand(*i);
				if (c.v[0] < new_pos.x) break;
				if (c.v[1] <= max_pos.y && c.v[2] >= min_pos.y) {
					if (~c.flags & 0x30) return true;
					if (c.v[1] <= min_pos.y) return true;
					if (c.v[2] >= max_pos.y) return true;
				}
			}
		}
		return false;
	}

bool state_functions::pathfinder_find_long_path(pathfinder& pf) const {
		if (pf.source_region == pf.destination_region) return false;

		struct node_t {
			node_t* prev = nullptr;
			xy_fp8 pos;
			const regions_t::region* region = nullptr;
			fp8 total_cost{};
			fp8 estimated_remaining_cost{};
			fp8 estimated_final_cost{};
			bool visited = false;
		};
		struct cmp_node {
			bool operator()(const node_t* a, const node_t* b) const {
				return a->estimated_final_cost < b->estimated_final_cost;
			}
		};
		a_vector<node_t*> open;

		a_list<node_t> all_nodes;

		node_t* goal_node = nullptr;

		auto region_pos = [&](const regions_t::region* r) {
			if (r == pf.source_region) return to_xy_fp8(pf.source);
			if (r == pf.destination_region) return to_xy_fp8(pf.destination);
			return r->center;
		};

		auto find = [&](const regions_t::region* from_region, const regions_t::region* to_region) {

			xy_fp8 to_pos = region_pos(to_region);

			all_nodes.clear();
			open.clear();
			goal_node = nullptr;

			all_nodes.emplace_back();
			node_t* start_node = &all_nodes.back();
			start_node->pos = region_pos(from_region);
			start_node->region = from_region;
			start_node->estimated_remaining_cost = fp8::integer(128 * 128);
			start_node->estimated_final_cost = start_node->estimated_remaining_cost;
			start_node->region->pathfinder_node = (void*)start_node;

			open.push_back(start_node);
			binary_heap_up(std::prev(open.end()), open.begin(), open.end(), cmp_node());

			while (!open.empty()) {
				node_t* cur = open.front();
				std::swap(open.front(), open.back());
				open.pop_back();
				binary_heap_down(open.begin(), open.begin(), open.end(), cmp_node());

				if (cur->region == to_region) {
					goal_node = cur;
					break;
				}
				cur->visited = true;

				auto add = [&](const regions_t::region* r) {
					if (open.size() == 125) return;
					if (all_nodes.size() == 350) return;
					xy_fp8 pos = region_pos(r);
					fp8 cost = xy_length(pos - cur->pos);
					if (r->group_index != pf.source_region->group_index) {
						cost *= 2;
					}
					fp8 total_cost = cur->total_cost + cost;
					node_t* n = (node_t*)r->pathfinder_node;
					if (!n) {
						all_nodes.emplace_back();
						n = &all_nodes.back();
						n->prev = cur;
						n->pos = pos;
						n->region = r;
						n->total_cost = total_cost;
						n->estimated_remaining_cost = xy_length(to_pos - pos);
						n->estimated_final_cost = n->total_cost + n->estimated_remaining_cost;
						n->visited = false;
						r->pathfinder_node = (void*)n;
						open.push_back(n);
						binary_heap_up(std::prev(open.end()), open.begin(), open.end(), cmp_node());
					} else if (cur->prev != n) {
						if (total_cost < n->total_cost) {
							n->prev = cur;
							n->total_cost = total_cost;
							fp8 estimated_final_cost = n->total_cost + n->estimated_remaining_cost;
							if (n->visited) {
								n->estimated_final_cost = estimated_final_cost;
								n->visited = false;
								open.push_back(n);
								binary_heap_up(std::prev(open.end()), open.begin(), open.end(), cmp_node());
							} else {
								if (estimated_final_cost >= n->estimated_final_cost) error("unreachable; cost did not decrease");
								n->estimated_final_cost = estimated_final_cost;
								binary_heap_up(std::find(open.begin(), open.end(), n), open.begin(), open.end(), cmp_node());
							}
						}
					}
				};
				for (auto* n : cur->region->walkable_neighbors) {
					add(n);
				}
				if (cur->region->group_index != pf.source_region->group_index) {
					for (auto* n : cur->region->non_walkable_neighbors) {
						add(n);
					}
				}
				if (open.size() > pf.long_highest_open_size) {
					pf.long_highest_open_size = open.size();
				}
				if (open.size() == 125) break;
				if (all_nodes.size() == 350) break;

			}
			if (!goal_node && !open.empty()) {
				goal_node = open.front();
			}

			if (!goal_node) {
				start_node->estimated_remaining_cost = xy_length(to_pos - start_node->region->center);
				fp8 best_cost = start_node->estimated_remaining_cost;
				node_t* best_node = start_node;
				for (auto i = std::next(all_nodes.begin()); i != all_nodes.end(); ++i) {
					if (i->estimated_remaining_cost < best_cost) {
						best_cost = i->estimated_remaining_cost;
						best_node = &*i;
					}
				}
				goal_node = best_node;
			}

		};

		bool path_is_reversed;
		if (pf.source_region->group_index == pf.destination_region->group_index) {
			find(pf.source_region, pf.destination_region);
			path_is_reversed = false;
		} else {
			find(pf.destination_region, pf.source_region);
			path_is_reversed = true;
			if (goal_node->region != pf.source_region) {
				for (auto& v : all_nodes) {
					v.region->pathfinder_node = nullptr;
				}
				find(pf.source_region, goal_node->region);
				path_is_reversed = false;
			}
		}

		pf.long_all_nodes_size = all_nodes.size();

		pf.long_path.clear();
		pf.full_long_path_size = 0;
		pf.current_long_path_index = (size_t)0 - 1;
		size_t full_path_size = 0;
		if (path_is_reversed) {
			size_t goal_group_index = goal_node->region->group_index;
			for (auto* n = goal_node; n; n = n->prev) {
				if (n->region->group_index != goal_group_index) break;
				if (pf.long_path.size() != 50) pf.long_path.push_back(n->region);
				++full_path_size;
			}
		} else {
			for (auto* n = goal_node; n; n = n->prev) {
				++full_path_size;
			}
			for (size_t i = full_path_size; i > 50; --i) {
				goal_node = goal_node->prev;
			}
			for (auto* n = goal_node; n; n = n->prev) {
				pf.long_path.push_front(n->region);
			}
		}
		pf.full_long_path_size = full_path_size;
		for (auto& v : all_nodes) {
			v.region->pathfinder_node = nullptr;
		}
		return !pf.long_path.empty();
	}

void state_functions::pathfinder_find_short_path(pathfinder& pf, xy target, const regions_t::region* target_region) const {
		bool target_is_destination = target == pf.destination;
		bool target_region_walkable = target_region && target_region->walkable();

		const regions_t::region* source_region = pf.source_region;
		const regions_t::region* destination_region = get_region_at(pf.destination);

		const regions_t::region* move_to_region = target_region ? target_region : destination_region;

		for (auto* nr : move_to_region->walkable_neighbors) {
			if (nr == source_region) continue;
			nr->pathfinder_flag = 1;
		}

		struct pf_search {
			const unit_t* u = nullptr;
			const unit_t* target_unit = nullptr;
			std::array<int, 4> inner;
			std::array<int, 4> outer;
			rect target_unit_bb;
			xy target;

			bool has_found_goal;
			xy cur_pos;
			xy cur_pos_max;
			xy cur_pos_min;

			std::array<a_vector<regions_t::contour>, 4> local_edges;

			std::array<const regions_t::contour*, 4> nearest_edge;

			struct neighbor_t {
				xy pos;
				int flags;
				bool is_goal;
			};
			static_vector<neighbor_t, 32> neighbors;

			a_vector<rect> visited_areas;
		};

		pf_search w;

		w.u = pf.u;
		w.target_unit = pf.target_unit;
		w.target = target;
		w.inner[0] = pf.u->unit_type->dimensions.from.y;
		w.outer[0] = pf.u->unit_type->dimensions.from.y + 1;
		w.inner[1] = -pf.u->unit_type->dimensions.to.x;
		w.outer[1] = -pf.u->unit_type->dimensions.to.x - 1;
		w.inner[2] = -pf.u->unit_type->dimensions.to.y;
		w.outer[2] = -pf.u->unit_type->dimensions.to.y - 1;
		w.inner[3] = pf.u->unit_type->dimensions.from.x;
		w.outer[3] = pf.u->unit_type->dimensions.from.x + 1;
		w.target_unit_bb = pf.target_unit_bb;

		struct node_t {
			node_t* prev = nullptr;
			xy pos;
			fp8 total_cost{};
			fp8 estimated_remaining_cost{};
			fp8 estimated_final_cost{};
			bool is_goal = false;
			int depth = 0;
			int directional_flags = 0;
			const regions_t::region* region = nullptr;
			bool is_target_region = false;
			bool is_neighbor_region = false;
			bool visited = false;
		};
		struct cmp_node {
			bool operator()(const node_t* a, const node_t* b) const {
				return a->estimated_final_cost < b->estimated_final_cost;
			}
		};
		static_vector<node_t*, 150> open;

		static_vector<node_t, 250> all_nodes;
		all_nodes.emplace_back();
		node_t* start_node = &all_nodes.back();
		start_node->pos = pf.source;
		start_node->estimated_remaining_cost = fp8::integer(128 * 128);
		start_node->estimated_final_cost = start_node->estimated_remaining_cost;
		start_node->directional_flags = 0xff;
		start_node->region = source_region;

		open.push_back(start_node);
		binary_heap_up(std::prev(open.end()), open.begin(), open.end(), cmp_node());

		struct visited {
			int x;
			a_vector<std::pair<int, int>> y;
		};

		a_vector<visited> pf_area_visited;
		pf_area_visited.push_back({0, {}});
		pf_area_visited.push_back({(int)game_st.map_width, {}});

		auto pf_remove_visited_flags = [&](xy pos, int flags) {
			auto cur = std::upper_bound(pf_area_visited.begin(), pf_area_visited.end(), pos.x, [&](int a, auto& b) {
				return a < b.x;
			});
			--cur;

			auto i = cur->y.begin();
			for (;i != cur->y.end(); ++i) {
				if (pos.y <= i->second) break;
			}
			if (i == cur->y.end()) return flags;
			int mask = 0;
			if (pos.y <= i->first) mask |= 0x19;
			if (pos.y >= i->second) mask |= 0x46;
			if (pos.x == cur->x) {
				mask |= 0x8c;
				if (cur != pf_area_visited.begin()) {
					auto prev = std::prev(cur);
					i = prev->y.begin();
					for (;i != prev->y.end(); ++i) {
						if (pos.y <= i->second) break;
					}
					if (i != prev->y.end()) {
						if (pos.y >= i->first && pos.y <= i->second) {
							mask &= 0x7f;
							if (pos.y > i->first) mask &= 0xf7;
							if (pos.y < i->second) mask &= 0xfb;
						}
					}
				}
			}
			auto next = std::next(cur);
			if (pos.x == next->x - 1) {
				mask |= 0x23;
				i = next->y.begin();
				for (;i != next->y.end(); ++i) {
					if (pos.y <= i->second) break;
				}
				if (i != next->y.end()) {
					if (pos.y >= i->first && pos.y <= i->second) {
						mask &= 0xdf;
						if (pos.y > i->first) mask &= 0xfe;
						if (pos.y < i->second) mask &= 0xfd;
					}
				}
			}
			return flags & mask;
		};

		auto merge_local_edge = [&](auto i, const auto& c) {
			if (c.v[1] + w.inner[c.flags & 3] <= i->v[2] + w.inner[(i->flags >> 2) & 3]) {
				if (c.v[2] + w.inner[(c.flags >> 2) & 3] >= i->v[1] + w.inner[i->flags & 3] - 1) {
					if (c.v[1] < i->v[1]) i->v[1] = c.v[1];
					if (c.v[2] > i->v[2]) i->v[2] = c.v[2];
					return true;
				}
			}
			return false;
		};

		auto pf_add_local_edge = [&](int n, const regions_t::contour& c) {
			auto& local_edges = w.local_edges[n];
			auto cmp_l = [&](auto& a, int b) {
				return a.v[0] < b;
			};
			auto i = std::lower_bound(local_edges.begin(), local_edges.end(), c.v[0], cmp_l);
			while (i != local_edges.end() && i->v[0] == c.v[0]) {
				if (merge_local_edge(i, c)) return;
				if (c.v[1] + w.inner[c.flags & 3] <= i->v[2] + w.inner[(i->flags >> 2) & 3]) break;
				++i;
			}
			local_edges.insert(i, c);
		};

		auto pf_push_back_local_edge = [&](int n, const regions_t::contour& c) {
			auto& local_edges = w.local_edges[n];
			if (!local_edges.empty() && local_edges.back().v[0] == c.v[0]) {
				if (merge_local_edge(std::prev(local_edges.end()), c)) return;
				auto i = std::prev(local_edges.end());
				if (c.v[1] + w.inner[c.flags & 3] <= i->v[2] + w.inner[(i->flags >> 2) & 3]) local_edges.insert(i, c);
				else local_edges.push_back(c);
			} else local_edges.push_back(c);
		};

		auto pf_add_local_terrain = [&]() {
			auto cmp_l = [&](const regions_t::contour& c, int v) {
				return c.v[0] < v;
			};
			auto cmp_u = [&](int v, const regions_t::contour& c) {
				return v < c.v[0];
			};
			auto& c0 = game_st.regions.contours[0];
			for (auto i = std::lower_bound(c0.begin(), c0.end(), w.cur_pos_min.y - w.inner[0] - 1, cmp_l); i != c0.end(); ++i) {
				if (i->v[0] > w.cur_pos.y - w.inner[0] - 1) break;
				if (i->v[1] + w.inner[i->flags & 3] <= w.cur_pos_max.x) {
					if (i->v[2] + w.inner[(i->flags >> 2) & 3] >= w.cur_pos_min.x) {
						pf_push_back_local_edge(0, *i);
					}
				}
			}
			auto& c1 = game_st.regions.contours[1];
			for (auto i = std::upper_bound(c1.begin(), c1.end(), w.cur_pos.x - w.inner[1], cmp_u); i != c1.end(); ++i) {
				if (i->v[0] > w.cur_pos_max.x - w.inner[1] + 1) break;
				if (i->v[1] + w.inner[i->flags & 3] <= w.cur_pos_max.y) {
					if (i->v[2] + w.inner[(i->flags >> 2) & 3] >= w.cur_pos_min.y) {
						pf_push_back_local_edge(1, *i);
					}
				}
			}
			auto& c2 = game_st.regions.contours[2];
			for (auto i = std::upper_bound(c2.begin(), c2.end(), w.cur_pos.y - w.inner[2], cmp_u); i != c2.end(); ++i) {
				if (i->v[0] > w.cur_pos_max.y - w.inner[2] + 1) break;
				if (i->v[1] + w.inner[i->flags & 3] <= w.cur_pos_max.x) {
					if (i->v[2] + w.inner[(i->flags >> 2) & 3] >= w.cur_pos_min.x) {
						pf_push_back_local_edge(2, *i);
					}
				}
			}
			auto& c3 = game_st.regions.contours[3];
			for (auto i = std::lower_bound(c3.begin(), c3.end(), w.cur_pos_min.x - w.inner[3] - 1, cmp_l); i != c3.end(); ++i) {
				if (i->v[0] > w.cur_pos.x - w.inner[3] - 1) break;
				if (i->v[1] + w.inner[i->flags & 3] <= w.cur_pos_max.y) {
					if (i->v[2] + w.inner[(i->flags >> 2) & 3] >= w.cur_pos_min.y) {
						pf_push_back_local_edge(3, *i);
					}
				}
			}
		};

		auto pf_add_local_units = [&]() {
			auto cmp_l = [&](auto& a, int b) {
				return a.value < b;
			};
			for (auto i = std::lower_bound(st.unit_finder_y.begin(), st.unit_finder_y.end(), w.cur_pos_min.y - w.inner[0] - 1, cmp_l); i != st.unit_finder_y.end(); ++i) {
				auto& bb = i->u->unit_finder_bounding_box;
				if (i->value >= w.cur_pos.y - w.inner[0]) break;
				if (i->value == bb.to.y) {
					regions_t::contour c;
					c.v[0] = bb.to.y;
					c.v[1] = bb.from.x;
					c.v[2] = bb.to.x;
					c.dir = 0;
					c.flags = 0x3d;
					if (c.v[1] + w.inner[1] <= w.cur_pos_max.x && c.v[2] + w.inner[3] >= w.cur_pos_min.x) {
						if (i->u == w.target_unit || pathfinder_unit_can_collide_with(pf, i->u)) {
							pf_add_local_edge(0, c);
						}
					}
				}
			}
			for (auto i = std::lower_bound(st.unit_finder_x.begin(), st.unit_finder_x.end(), w.cur_pos.x - w.inner[1], cmp_l); i != st.unit_finder_x.end(); ++i) {
				auto& bb = i->u->unit_finder_bounding_box;
				if (i->value > w.cur_pos_max.x - w.inner[1] + 1) break;
				if (i->value == bb.from.x) {
					regions_t::contour c;
					c.v[0] = bb.from.x;
					c.v[1] = bb.from.y;
					c.v[2] = bb.to.y;
					c.dir = 1;
					c.flags = 0x32;
					if (c.v[1] + w.inner[2] <= w.cur_pos_max.y && c.v[2] + w.inner[0] >= w.cur_pos_min.y) {
						if (i->u == w.target_unit || pathfinder_unit_can_collide_with(pf, i->u)) {
							pf_add_local_edge(1, c);
						}
					}
				}
			}
			for (auto i = std::lower_bound(st.unit_finder_y.begin(), st.unit_finder_y.end(), w.cur_pos.y - w.inner[2], cmp_l); i != st.unit_finder_y.end(); ++i) {
				auto& bb = i->u->unit_finder_bounding_box;
				if (i->value > w.cur_pos_max.y - w.inner[2] + 1) break;
				if (i->value == bb.from.y) {
					regions_t::contour c;
					c.v[0] = bb.from.y;
					c.v[1] = bb.from.x;
					c.v[2] = bb.to.x;
					c.dir = 2;
					c.flags = 0x3d;
					if (c.v[1] + w.inner[1] <= w.cur_pos_max.x && c.v[2] + w.inner[3] >= w.cur_pos_min.x) {
						if (i->u == w.target_unit || pathfinder_unit_can_collide_with(pf, i->u)) {
							pf_add_local_edge(2, c);
						}
					}
				}
			}
			for (auto i = std::lower_bound(st.unit_finder_x.begin(), st.unit_finder_x.end(), w.cur_pos_min.x - w.inner[3] - 1, cmp_l); i != st.unit_finder_x.end(); ++i) {
				auto& bb = i->u->unit_finder_bounding_box;
				if (i->value >= w.cur_pos.x - w.inner[3]) break;
				if (i->value == bb.to.x) {
					regions_t::contour c;
					c.v[0] = bb.to.x;
					c.v[1] = bb.from.y;
					c.v[2] = bb.to.y;
					c.dir = 3;
					c.flags = 0x32;
					if (c.v[1] + w.inner[2] <= w.cur_pos_max.y && c.v[2] + w.inner[0] >= w.cur_pos_min.y) {
						if (i->u == w.target_unit || pathfinder_unit_can_collide_with(pf, i->u)) {
							pf_add_local_edge(3, c);
						}
					}
				}
			}
		};

		auto pf_local_edges_find = [&](int dir, int v, int v0, int v1, int v2) -> const regions_t::contour* {

			auto cmp_u = [&](int v, const regions_t::contour& c) {
				return v < c.v[0];
			};
			auto cmp_l = [&](const regions_t::contour& c, int v) {
				return c.v[0] < v;
			};

			if (dir == 0) {
				auto& c0 = w.local_edges[0];
				for (auto i = std::upper_bound(c0.begin(), c0.end(), v - w.inner[0], cmp_u); i != c0.begin();) {
					--i;
					if (i->v[0] + w.inner[0] < v2) break;
					if (std::max(i->v[1] + w.inner[i->flags & 3], v0) <= std::min(i->v[2] + w.inner[(i->flags >> 2) & 3], v1)) return &*i;
				}
			} else if (dir == 1) {
				auto& c1 = w.local_edges[1];
				for (auto i = std::lower_bound(c1.begin(), c1.end(), v - w.inner[1], cmp_l); i != c1.end(); ++i) {
					if (i->v[0] + w.inner[1] > v2) break;
					if (std::max(i->v[1] + w.inner[i->flags & 3], v0) <= std::min(i->v[2] + w.inner[(i->flags >> 2) & 3], v1)) return &*i;
				}
			} else if (dir == 2) {
				auto& c2 = w.local_edges[2];
				for (auto i = std::lower_bound(c2.begin(), c2.end(), v - w.inner[2], cmp_l); i != c2.end(); ++i) {
					if (i->v[0] + w.inner[2] > v2) break;
					if (std::max(i->v[1] + w.inner[i->flags & 3], v0) <= std::min(i->v[2] + w.inner[(i->flags >> 2) & 3], v1)) return &*i;
				}
			} else if (dir == 3) {
				auto& c3 = w.local_edges[3];
				for (auto i = std::upper_bound(c3.begin(), c3.end(), v - w.inner[3], cmp_u); i != c3.begin();) {
					--i;
					if (i->v[0] + w.inner[3] < v2) break;
					if (std::max(i->v[1] + w.inner[i->flags & 3], v0) <= std::min(i->v[2] + w.inner[(i->flags >> 2) & 3], v1)) return &*i;
				}
			}
			return nullptr;
		};

		auto pf_add_neighbor = [&](xy pos, int flags) {
			if (!is_in_map_bounds(pos)) return;
			if (pos == w.cur_pos) return;
			bool is_goal = false;
			if (w.target_unit) {
				if (pos.x == w.target_unit_bb.from.x || pos.x == w.target_unit_bb.to.x) {
					if (pos.y >= w.target_unit_bb.from.y && pos.y <= w.target_unit_bb.to.y) {
						is_goal = true;
					}
				}
				if (pos.y == w.target_unit_bb.from.y || pos.y == w.target_unit_bb.to.y) {
					if (pos.x >= w.target_unit_bb.from.x && pos.x <= w.target_unit_bb.to.x) {
						is_goal = true;
					}
				}
			}
			if (pos == target) is_goal = true;
			if (is_goal) {
				flags = 0xff;
				w.has_found_goal = true;
			}
			if (w.neighbors.size() < 32) {
				if (is_goal || w.neighbors.empty()) {
					w.neighbors.push_back({pos, flags, is_goal});
				} else {
					auto i = std::find_if(w.neighbors.begin(), w.neighbors.end(), [&](auto& v) {
						return v.pos == pos;
					});
					if (i != w.neighbors.end()) i->flags &= flags;
					else w.neighbors.push_back({pos, flags, is_goal});
				}
			}
		};

		auto visit_area = [&](int from_x, int from_y, int to_x, int to_y) {
			if (to_x < from_x) std::swap(from_x, to_x);
			if (to_y < from_y) std::swap(from_y, to_y);
			if (w.target.x >= from_x && w.target.x <= to_x) {
				if (w.target.y >= from_y && w.target.y <= to_y) {
					w.neighbors.push_back({w.target, 0xff, true});
					w.has_found_goal = true;
				}
			}
			w.visited_areas.push_back({xy{from_x, from_y}, xy{to_x, to_y}});
		};

		auto add_neighbors = [&](int n) {
			regions_t::contour c{};
			xy pos = w.cur_pos;
			xy pos_max = w.cur_pos_max;
			xy pos_min = w.cur_pos_min;
			auto expand_inner = [&](regions_t::contour c) {
				c.v[0] += w.inner[c.dir];
				c.v[1] += w.inner[c.flags & 3];
				c.v[2] += w.inner[(c.flags >> 2) & 3];
				return c;
			};
			auto expand_outer = [&](regions_t::contour c) {
				c.v[0] += w.outer[c.dir];
				c.v[1] += w.outer[c.flags & 3];
				c.v[2] += w.outer[(c.flags >> 2) & 3];
				return c;
			};
			if (n == 0) {
				if (pos.x < pos_max.x) {
					int xval = pos_max.x;
					int yval = pos_min.y;
					int edge_y = pos_min.y;
					if (w.nearest_edge[1]) {
						auto* i = w.nearest_edge[1];
						edge_y = i->v[1] + w.inner[i->flags & 3] - 1;
						if (edge_y > yval) yval = edge_y;
					}
					int flags = 0x3b;
					auto* i = pf_local_edges_find(0, pos.y - 1, pos.x, xval, yval - 1);
					if (i) {
						c = expand_outer(*i);
						yval = c.v[0];
						if (xval == c.v[2]) {
							if (c.flags & 0x20) flags = 0x33;
							else flags = 0;
						} else if (xval < c.v[2]) {
							flags = 0x22;
						}
					}
					if (w.nearest_edge[1]) {
						flags &= 0xfd;
						if (edge_y < yval) flags &= 0xde;
					}
					if (yval >= pos.y) {
						flags |= 0x44;
					} else {
						pf_add_neighbor({xval, pos.y}, 0xe7);
					}
					pf_add_neighbor({xval, yval}, flags);
					if (yval == pos_min.y) pf_add_neighbor({pos.x, yval}, 0xdd);
					if (i) {
						if (xval > c.v[2]) pf_add_neighbor({c.v[2], c.v[0]}, 0x11);
						while (true) {
							if (c.v[1] < pos.x) {
								pos_max.x = pos.x;
								break;
							}
							pos_max.x = c.v[1];
							pf_add_neighbor({c.v[1], c.v[0]}, 0x18);
							if (i == &w.local_edges[0].front()) break;
							--i;
							c = expand_outer(*i);
							if (c.v[0] != yval) break;
							if (c.v[2] < pos.x) break;
							if (c.v[2] <= xval) pf_add_neighbor({c.v[2], c.v[0]}, 0x11);
						}
					}
					visit_area(pos.x, pos.y, xval, yval);
					pos.y = yval;
				}
				if (pos.y > pos_min.y) {
					int xval = pos_max.x;
					int yval = pos_min.y;
					int edge_x = pos_min.y;
					if (w.nearest_edge[0]) {
						auto* i = w.nearest_edge[0];
						edge_x = i->v[2] + w.inner[(i->flags >> 2) & 3] + 1;
						if (edge_x < xval) xval = edge_x;
					}
					int flags = 0x3b;
					auto* i = pf_local_edges_find(1, pos.x + 1, yval, pos.y, xval + 1);
					if (i) {
						c = expand_outer(*i);
						xval = c.v[0];
						if (yval == c.v[1]) {
							if (c.flags & 0x10) flags = 0x39;
							else flags = 0;
						} else if (yval > c.v[1]) {
							flags = 0x18;
						}
					}
					if (w.nearest_edge[0]) {
						flags &= 0xf7;
						if (edge_x > xval) flags &= 0xde;
					}
					if (xval <= pos.x) {
						flags |= 0x84;
					} else {
						pf_add_neighbor({pos.x, yval}, 0xdd);
					}
					pf_add_neighbor({xval, yval}, flags);
					if (xval < pos_max.x) pf_add_neighbor({xval, pos.y}, 1);
					if (i) {
						if (yval < c.v[1]) pf_add_neighbor({c.v[0], c.v[1]}, 0x21);
						while (c.v[2] <= pos.y) {
							pf_add_neighbor({c.v[0], c.v[2]}, 0x22);
							if (i == &w.local_edges[1].back()) break;
							++i;
							c = expand_outer(*i);
							if (c.v[0] != xval || c.v[1] > pos.y) {
								pf_add_neighbor({xval, pos.y}, 0x21);
								break;
							}
							if (c.v[1] >= yval) pf_add_neighbor({c.v[0], c.v[1]}, 0x21);
						}
					}
					visit_area(pos.x, pos.y, xval, yval);
				}
				return false;
			} else if (n == 1) {
				if (pos.x < pos_max.x) {
					int xval = pos_max.x;
					int yval = pos_max.y;
					int edge_y = pos_max.y;
					if (w.nearest_edge[1]) {
						auto* i = w.nearest_edge[1];
						edge_y = i->v[2] + w.inner[(i->flags >> 2) & 3] + 1;
						if (edge_y < yval) yval = edge_y;
					}
					int flags = 0x67;
					auto* i = pf_local_edges_find(2, pos.y + 1, pos.x, xval, yval + 1);
					if (i) {
						c = expand_outer(*i);
						if (pos.x < c.v[1]) pf_add_neighbor({c.v[1], c.v[0]}, 0x44);
						yval = c.v[0];
						pos_max.x = c.v[1];
						while (c.v[2] < xval) {
							pf_add_neighbor({c.v[2], c.v[0]}, 0x42);
							if (i == &w.local_edges[2].back()) break;
							++i;
							auto ic = expand_inner(*i);
							if (ic.v[0] - 1 != yval) break;
							if (ic.v[1] - 1 >= xval) break;
							c = expand_outer(*i);
							if (c.v[1] <= xval) pf_add_neighbor({c.v[1], c.v[0]}, 0x44);
						}
						if (xval == c.v[2]) {
							if (c.flags & 0x20) flags = 0x63;
							else flags = 0;
						} else if (xval < c.v[2]) {
							flags = 0x21;
						}
					}
					if (w.nearest_edge[1]) {
						flags &= 0xfe;
						if (edge_y > yval) flags &= 0xdd;
					}
					if (yval <= pos.y) {
						flags |= 0x18;
					} else {
						pf_add_neighbor({xval, pos.y}, 0xbb);
					}
					pf_add_neighbor({xval, yval}, flags);
					if (yval == pos_max.y) pf_add_neighbor({pos.x, yval}, 0xde);
					visit_area(pos.x, pos.y, xval, yval);
					pos.y = yval;
				}
				if (pos.y < pos_max.y) {
					int xval = pos_max.x;
					int yval = pos_max.y;
					int edge_x = pos_max.x;
					if (w.nearest_edge[2]) {
						auto* i = w.nearest_edge[2];
						edge_x = i->v[2] + w.inner[(i->flags >> 2) & 3] + 1;
						if (edge_x < xval) xval = edge_x;
					}
					int flags = 0x67;
					auto* i = pf_local_edges_find(1, pos.x + 1, pos.y, yval, xval + 1);
					if (i) {
						c = expand_outer(*i);
						if (c.v[0] < pos_max.x) pf_add_neighbor({c.v[0], pos.y}, 2);
						if (c.v[1] > pos.y) pf_add_neighbor({c.v[0], c.v[1]}, 0x21);
						xval = c.v[0];
						while (c.v[2] < yval) {
							pf_add_neighbor({c.v[0], c.v[2]}, 0x22);
							if (i == &w.local_edges[1].back()) break;
							++i;
							auto ic = expand_inner(*i);
							if (ic.v[0] - 1 != xval) break;
							if (ic.v[1] - 1 >= yval) break;
							c = expand_outer(*i);
							if (pos.y <= c.v[1] && c.v[1] <= pos_max.y) pf_add_neighbor({c.v[0], c.v[1]}, 0x21);
						}
						if (yval == c.v[2]) {
							if (c.flags & 0x20) flags = 0x66;
							else flags = 0;
						} else if (yval < c.v[2]) {
							flags = 0x44;
						}
					}
					if (w.nearest_edge[2]) {
						flags &= 0xfb;
						if (edge_x > xval) flags &= 0xbd;
					}
					if (xval <= pos.x) {
						flags |= 0x88;
					} else {
						pf_add_neighbor({pos.x, yval}, 0xde);
					}
					pf_add_neighbor({xval, yval}, flags);
					visit_area(pos.x, pos.y, xval, yval);
				}
				return false;
			} else if (n == 2) {
				if (pos.x > pos_min.x) {
					int xval = pos_min.x;
					int yval = pos_max.y;
					int edge_y = pos_max.y;
					if (w.nearest_edge[3]) {
						auto* i = w.nearest_edge[3];
						edge_y = i->v[2] + w.inner[(i->flags >> 2) & 3] + 1;
						if (edge_y < yval) yval = edge_y;
					}
					int flags = 0xce;
					auto* i = pf_local_edges_find(2, pos.y + 1, xval, pos.x, yval + 1);
					if (i) {
						c = expand_outer(*i);
						yval = c.v[0];
						if (xval == c.v[1]) {
							if (c.flags & 0x10) flags = 0xcc;
							else flags = 0;
						} else if (xval > c.v[1]) {
							flags = 0x88;
						}
					}
					if (w.nearest_edge[3]) {
						flags &= 0xf7;
						if (edge_y > yval) flags &= 0x7b;
					}
					if (yval <= pos.y) {
						flags |= 0x11;
					} else {
						pf_add_neighbor({xval, pos.y}, 0xbd);
					}
					pf_add_neighbor({xval, yval}, flags);
					if (yval == pos_max.y) pf_add_neighbor({pos.x, yval}, 0x77);
					if (i) {
						if (xval < c.v[1]) pf_add_neighbor({c.v[1], c.v[0]}, 0x44);
						while (true) {
							if (c.v[2] > pos.x) {
								pf_add_neighbor({pos.x, c.v[0]}, 0x21);
								pos_min.x = pos.x;
								break;
							}
							pos_min.x = c.v[2];
							pf_add_neighbor({c.v[2], c.v[0]}, 0x42);
							if (i == &w.local_edges[2].back()) break;
							++i;
							c = expand_outer(*i);
							if (c.v[0] != yval) break;
							if (c.v[1] > pos.x) break;
							pf_add_neighbor({c.v[1], c.v[0]}, 0x44);
						}
					}
					visit_area(pos.x, pos.y, xval, yval);
					pos.y = yval;
				}
				if (pos.y < pos_max.y) {
					int xval = pos_min.x;
					int yval = pos_max.y;
					int edge_x = pos_min.y;
					if (w.nearest_edge[2]) {
						auto* i = w.nearest_edge[2];
						edge_x = i->v[1] + w.inner[i->flags & 3] - 1;
						if (edge_x > xval) xval = edge_x;
					}
					int flags = 0xce;
					auto* i = pf_local_edges_find(3, pos.x - 1, pos.y, yval, xval - 1);
					if (i) {
						c = expand_outer(*i);
						xval = c.v[0];
						if (yval == c.v[2]) {
							if (c.flags & 0x20) flags = 0xc6;
							else flags = 0;
						} else if (yval < c.v[2]) {
							flags = 0x42;
						}
					}
					if (w.nearest_edge[2]) {
						flags &= 0xfd;
						if (edge_x < xval) flags &= 0xbb;
					}
					if (xval >= pos.x) {
						flags |= 0x22;
					} else {
						pf_add_neighbor({pos.x, yval}, 0x77);
					}
					pf_add_neighbor({xval, yval}, flags);
					if (xval > pos_min.x) pf_add_neighbor({xval, pos.y}, 4);
					if (i) {
						if (yval > c.v[2]) pf_add_neighbor({c.v[0], c.v[2]}, 0x84);
						while (c.v[1] >= pos.y) {
							pf_add_neighbor({c.v[0], c.v[1]}, 0x88);
							if (i == &w.local_edges[3].front()) break;
							--i;
							c = expand_outer(*i);
							if (c.v[0] != xval || c.v[2] < pos.y) {
								pf_add_neighbor({xval, pos.y}, 0x84);
								break;
							}
							if (c.v[2] <= yval) pf_add_neighbor({c.v[0], c.v[2]}, 0x84);
						}
					}
					visit_area(pos.x, pos.y, xval, yval);
				}
				return false;
			} else {
				if (pos.x > pos_min.x) {
					int xval = pos_min.x;
					int yval = pos_min.y;
					int edge_y = pos_min.y;
					if (w.nearest_edge[3]) {
						auto* i = w.nearest_edge[3];
						edge_y = i->v[1] + w.inner[i->flags & 3] - 1;
						if (edge_y > yval) yval = edge_y;
					}
					int flags = 0x9d;
					auto* i = pf_local_edges_find(0, pos.y - 1, xval, pos.x, yval - 1);
					if (i) {
						c = expand_outer(*i);
						if (pos.x <= c.v[2]) {
							pf_add_neighbor({pos.x, c.v[0]}, 0x22);
						} else {
							pf_add_neighbor({c.v[2], c.v[0]}, 0x11);
						}
						yval = c.v[0];
						pos_min.x = c.v[2];
						while (c.v[1] > xval) {
							pf_add_neighbor({c.v[1], c.v[0]}, 0x18);
							if (i == &w.local_edges[0].front()) break;
							--i;
							auto ic = expand_inner(*i);
							if (ic.v[0] + 1 != yval) break;
							if (ic.v[2] + 1 <= xval) break;
							c = expand_outer(*i);
							if (c.v[2] >= xval) pf_add_neighbor({c.v[2], c.v[0]}, 0x11);
						}
						if (xval == c.v[1]) {
							if (c.flags & 0x10) flags = 0x9c;
							else flags = 0;
						} else if (xval > c.v[1]) {
							flags = 0x84;
						}
					}
					if (w.nearest_edge[3]) {
						flags &= 0xfb;
						if (edge_y < yval) flags &= 0x77;
					}
					if (yval >= pos.y) {
						flags |= 0x44;
					} else {
						pf_add_neighbor({xval, pos.y}, 0xee);
					}
					pf_add_neighbor({xval, yval}, flags);
					if (yval == pos_min.y) pf_add_neighbor({pos.x, yval}, 0x7b);
					visit_area(pos.x, pos.y, xval, yval);
					pos.y = yval;
				}
				if (pos.y > pos_min.y) {
					int xval = pos_min.x;
					int yval = pos_min.y;
					int edge_x = pos_min.x;
					if (w.nearest_edge[0]) {
						auto* i = w.nearest_edge[0];
						edge_x = i->v[1] + w.inner[i->flags & 3] - 1;
						if (edge_x > xval) xval = edge_x;
					}
					int flags = 0x9d;
					auto* i = pf_local_edges_find(3, pos.x - 1, yval, pos.y, xval - 1);
					if (i) {
						c = expand_outer(*i);
						if (c.v[0] > pos_min.x) pf_add_neighbor({c.v[0], pos.y}, 8);
						if (c.v[2] < pos.y) pf_add_neighbor({c.v[0], c.v[2]}, 0x84);
						xval = c.v[0];
						while (c.v[1] > yval) {
							pf_add_neighbor({c.v[0], c.v[1]}, 0x88);
							if (i == &w.local_edges[3].front()) break;
							--i;
							auto ic = expand_inner(*i);
							if (ic.v[0] + 1 != xval) break;
							if (ic.v[2] + 1 <= yval) break;
							c = expand_outer(*i);
							if (c.v[2] >= yval) pf_add_neighbor({c.v[0], c.v[2]}, 0x84);
						}
						if (yval == c.v[1]) {
							if (c.flags & 0x10) flags = 0x99;
							else flags = 0;
						} else if (yval > c.v[1]) {
							flags = 0x11;
						}
					}
					if (w.nearest_edge[0]) {
						flags &= 0xfe;
						if (edge_x < xval) flags &= 0xe7;
					}
					if (xval >= pos.x) {
						flags |= 0x21;
					} else {
						pf_add_neighbor({pos.x, yval}, 0x7b);
					}
					pf_add_neighbor({xval, yval}, flags);
					visit_area(pos.x, pos.y, xval, yval);
				}
				return false;
			}
		};

		auto pf_mark_visited = [&](rect area) {
			auto next = std::upper_bound(pf_area_visited.begin(), pf_area_visited.end(), area.from.x, [&](int a, auto& b) {
				return a < b.x;
			});
			auto cur = std::prev(next);
			if (area.from.x > cur->x) {
				if (pf_area_visited.size() == 128 + 1) return;
				cur = pf_area_visited.insert(next, {area.from.x, cur->y});
				next = std::next(cur);
			}
			if (area.from.x > area.to.x) return;
			do {
				if (next->x > area.to.x + 1) {
					if (pf_area_visited.size() == 128 + 1) return;
					next = pf_area_visited.insert(next, {area.to.x + 1, cur->y});
					cur = std::prev(next);
				}
				auto i = cur->y.begin();
				for (;i != cur->y.end(); ++i) {
					if (area.from.y <= i->second + 1) break;
				}
				if (i == cur->y.end()) {
					if (cur->y.size() == 10) return;
					cur->y.insert(i, {area.from.y, area.to.y});
				} else {
					if (area.to.y < i->first - 1 || area.from.y > i->second + 1)  {
						if (cur->y.size() == 10) return;
						cur->y.insert(i, {area.from.y, area.to.y});
					} else {
						if (i->first > area.from.y) i->first = area.from.y;
						if (i->second < area.to.y) i->second = area.to.y;
						auto t = cur->y.begin();
						for (auto n = std::next(t); n != cur->y.end(); n = std::next(t)) {
							if (n->first - 1 <= t->second) {
								if (n->second > t->second) t->second = n->second;
								t = std::prev(cur->y.erase(n));
							} else t = n;
						}
					}
				}
				++cur;
				++next;
			} while (cur->x <= area.to.x);
		};

		auto pf_generate_neighbors  = [&](xy pos, int flags) {
			w.has_found_goal = false;
			w.neighbors.clear();
			w.visited_areas.clear();

			w.cur_pos = pos;
			w.cur_pos_max = pos + xy(64, 64);
			w.cur_pos_min = pos - xy(64, 64);
			if (pos.x < 64) w.cur_pos_min.x = 0;
			if (pos.y < 64) w.cur_pos_min.y = 0;
			if ((size_t)pos.x + 64 >= game_st.map_width) w.cur_pos_max.x = (int)game_st.map_width - 1;
			if ((size_t)pos.y + 64 >= game_st.map_height) w.cur_pos_max.y = (int)game_st.map_height - 1;
			if ((flags & (0x10 | (8|1))) == 0) w.cur_pos_min.y = pos.y;
			if ((flags & (0x20 | (1|2))) == 0) w.cur_pos_max.x = pos.x;
			if ((flags & (0x40 | (2|4))) == 0) w.cur_pos_max.y = pos.y;
			if ((flags & (0x80 | (4|8))) == 0) w.cur_pos_min.x = pos.x;

			for (auto& v : w.local_edges) v.clear();

			pf_add_local_terrain();
			pf_add_local_units();

			w.nearest_edge[0] = pf_local_edges_find(0, pos.y, pos.x, pos.x, w.cur_pos_min.y - 1);
			if (w.nearest_edge[0]) w.cur_pos_min.y = w.nearest_edge[0]->v[0] + w.inner[0] + 1;
			w.nearest_edge[1] = pf_local_edges_find(1, pos.x, pos.y, pos.y, w.cur_pos_max.x + 1);
			if (w.nearest_edge[1]) w.cur_pos_max.x = w.nearest_edge[1]->v[0] + w.inner[1] - 1;
			w.nearest_edge[2] = pf_local_edges_find(2, pos.y, pos.x, pos.x, w.cur_pos_max.y + 1);
			if (w.nearest_edge[2]) w.cur_pos_max.y = w.nearest_edge[2]->v[0] + w.inner[2] - 1;
			w.nearest_edge[3] = pf_local_edges_find(3, pos.x, pos.y, pos.y, w.cur_pos_min.x - 1);
			if (w.nearest_edge[3]) w.cur_pos_min.x = w.nearest_edge[3]->v[0] + w.inner[3] + 1;

			if (w.cur_pos_min.y == pos.y && w.cur_pos_max.x == pos.x) flags &= ~1;
			if (w.cur_pos_max.y == pos.y) {
				if (w.cur_pos_max.x == pos.x) flags &= ~2;
				if (w.cur_pos_min.x == pos.x) flags &= ~4;
			}
			if (w.cur_pos_min.y == pos.y) {
				if (w.cur_pos_min.x == pos.x) flags &= ~8;
				if (w.cur_pos_min.y == pos.y) flags &= ~0x10;
			}
			if (w.cur_pos_max.x == pos.x) flags &= ~0x20;
			if (w.cur_pos_max.y == pos.y) flags &= ~0x40;
			if (w.cur_pos_min.x == pos.x) flags &= ~0x80;

			if (flags & 0x10) {
				flags |= 9;
				pf_add_neighbor({pos.x, w.cur_pos_min.y}, w.nearest_edge[0] ? 0xa6 : 0xbf);
			}
			if (flags & 0x20) {
				flags |= 3;
				pf_add_neighbor({w.cur_pos_max.x, pos.y}, w.nearest_edge[1] ? 0x5c : 0x7f);
			}
			if (flags & 0x40) {
				flags |= 6;
				pf_add_neighbor({pos.x, w.cur_pos_max.y}, w.nearest_edge[2] ? 0xa9 : 0xef);
			}
			if (flags & 0x80) {
				flags |= 0xc;
				pf_add_neighbor({w.cur_pos_min.x, pos.y}, w.nearest_edge[3] ? 0x53 : 0xdf);
			}

			for (int dir = 0; dir != 4; ++dir) {
				if (flags & (1 << dir)) {
					if (add_neighbors(dir)) break;
				}
			}

			for (auto& v : w.visited_areas) {
				pf_mark_visited(v);
			}

		};

		bool has_found_goal = false;
		bool is_tired = false;
		int n_open_nodes_in_neighbor_region = 0;
		int n_open_nodes_in_target_region = 0;

		node_t* goal_node = nullptr;
		while (!open.empty()) {

			node_t* cur = open.front();
			std::swap(open.front(), open.back());
			open.pop_back();
			binary_heap_down(open.begin(), open.begin(), open.end(), cmp_node());
			if (cur->is_goal) {
				goal_node = cur;
				pf.destination_reached = true;
				break;
			}

			if (cur->directional_flags != 0) {
				cur->directional_flags = pf_remove_visited_flags(cur->pos, cur->directional_flags);
			}

			bool is_exhausted;
			if (n_open_nodes_in_target_region <= 0 || has_found_goal || (target_is_destination && all_nodes.size() < 150)) {
				is_exhausted = is_tired;
			} else {
				is_exhausted = true;
				is_tired = true;
			}
			if (n_open_nodes_in_neighbor_region && !has_found_goal) {
				if (all_nodes.size() >= 200) {
					is_exhausted = true;
					is_tired = true;
				}
			}
			if (cur->is_target_region && is_exhausted) {
				goal_node = cur;
				break;
			}
			cur->visited = true;
			if (cur->is_target_region) --n_open_nodes_in_target_region;
			if (cur->is_neighbor_region) {
				--n_open_nodes_in_neighbor_region;
				if (is_exhausted) break;
			}
			if (has_found_goal || is_exhausted || cur->directional_flags == 0) {
				continue;
			}
			pf_generate_neighbors(cur->pos, cur->directional_flags);

			bool found_goal = false;
			for (auto& v : w.neighbors) {
				if (v.is_goal) {
					found_goal = true;
				} else {
					if (v.flags) {
						v.flags = pf_remove_visited_flags(v.pos, v.flags);
						if (!v.flags) continue;
					}
				}
				auto* n_region = get_region_at(v.pos);
				fp8 cost = xy_length(to_xy_fp8(v.pos) - to_xy_fp8(cur->pos));
				if (target_region_walkable && n_region != target_region && n_region != source_region) {
					cost *= 2;
				}
				fp8 total_cost = cur->total_cost + cost;
				node_t* n = nullptr;
				for (auto i = std::next(all_nodes.begin()); i != all_nodes.end(); ++i) {
					if (i->pos == v.pos) {
						n = &*i;
						break;
					}
				}
				if (!n) {
					all_nodes.emplace_back();
					n = &all_nodes.back();
					n->prev = cur;
					n->pos = v.pos;
					n->region = n_region;
					n->depth = cur->depth + 1;
					n->directional_flags = v.flags;
					n->total_cost = total_cost;
					n->estimated_remaining_cost = xy_length(to_xy_fp8(target) - to_xy_fp8(n->pos));
					n->estimated_final_cost = n->total_cost + n->estimated_remaining_cost;
					n->visited = n->directional_flags == 0 && !n->is_goal;
					n->is_target_region = n->region == target_region;
					n->is_neighbor_region = n->region->pathfinder_flag != 0;
					n->is_goal = v.is_goal;
					if (!n->visited) {
						open.push_back(n);
						binary_heap_up(std::prev(open.end()), open.begin(), open.end(), cmp_node());
						if (n->is_target_region) ++n_open_nodes_in_target_region;
						if (n->is_neighbor_region) ++n_open_nodes_in_neighbor_region;
					}
					if (open.size() == 150) break;
					if (all_nodes.size() == 250) break;
				} else if (cur->prev != n) {
					if (total_cost < n->total_cost) {
						n->prev = cur;
						n->depth = cur->depth + 1;
						n->total_cost = total_cost;
						fp8 estimated_final_cost = n->total_cost + n->estimated_remaining_cost;
						if (n->visited) {
							n->directional_flags = v.flags;
							n->estimated_final_cost = estimated_final_cost;
							n->visited = false;
							n->is_goal = v.is_goal;
							open.push_back(n);
							binary_heap_up(std::prev(open.end()), open.begin(), open.end(), cmp_node());
							if (n->is_target_region) ++n_open_nodes_in_target_region;
							if (n->is_neighbor_region) ++n_open_nodes_in_neighbor_region;
						} else {
							n->estimated_final_cost = estimated_final_cost;
							binary_heap_up(std::find(open.begin(), open.end(), n), open.begin(), open.end(), cmp_node());
						}
						if (open.size() == 150) break;
					} else if (!n->visited) n->directional_flags &= v.flags;
				}
			}

			if (open.size() > pf.short_highest_open_size) {
				pf.short_highest_open_size = open.size();
			}

			has_found_goal = found_goal;
			if (open.size() == 150 || all_nodes.size() == 250) {
				if (!found_goal && !n_open_nodes_in_target_region) break;
			}
		}

		if (!goal_node) {
			int n_unvisited_nodes = 0;
			int n_unvisited_destination_region_nodes = 0;

			for (auto i = std::next(all_nodes.begin()); i != all_nodes.end(); ++i) {
				if (i->region->pathfinder_flag) ++i->region->pathfinder_flag;
				if (!i->visited) {
					if (i->directional_flags) i->directional_flags = pf_remove_visited_flags(i->pos, i->directional_flags);
					if (i->directional_flags) {
						++n_unvisited_nodes;
						if (i->region == destination_region) ++n_unvisited_destination_region_nodes;
					} else {
						i->visited = true;
						if (i->is_target_region) --n_open_nodes_in_target_region;
					}
				}
			}

			if (target_is_destination) {
				n_unvisited_nodes = n_unvisited_destination_region_nodes;
				for (auto* nr : move_to_region->walkable_neighbors) {
					if (nr == source_region) continue;
					if (nr->pathfinder_flag < 2) {
						++n_unvisited_nodes;
						break;
					} else {
						n_unvisited_nodes -= nr->pathfinder_flag / 2;
						if (n_unvisited_nodes < 0) n_unvisited_nodes = 0;
					}
				}
			}
			goal_node = start_node;
			start_node->estimated_remaining_cost = xy_length(to_xy_fp8(target - start_node->pos));
			if (n_unvisited_nodes == 0 && n_open_nodes_in_target_region == 0) {
				fp8 best_cost = fp8::integer(128 * 128);
				if (n_open_nodes_in_target_region == 0) best_cost = start_node->estimated_remaining_cost;
				node_t* best_node = start_node;
				for (auto i = std::next(all_nodes.begin()); i != all_nodes.end(); ++i) {
					if (i->estimated_remaining_cost < best_cost) {
						if (target_is_destination || i->region == source_region || (n_open_nodes_in_target_region && i->region == destination_region)) {
							best_cost = i->estimated_remaining_cost;
							best_node = &*i;
						}
					}
				}
				goal_node = best_node;
				pf.destination_reached = true;
				pf.is_stuck = true;
			} else {
				fp8 best_cost = fp8::integer(128 * 128);
				node_t* best_node = start_node;
				for (auto i = std::next(all_nodes.begin()); i != all_nodes.end(); ++i) {
					fp8 cost = i->estimated_remaining_cost;
					if (i->region == destination_region || i->region == target_region) {
						cost += i->total_cost / 2;
					} else {
						if (i->region->pathfinder_flag) {
							cost = cost * 3 / 2;
						} else {
							if (i->region == source_region) cost *= 2;
							else cost *= 4;
						}
					}
					if (i->visited) cost *= 32;
					if (cost < best_cost) {
						best_cost = cost;
						best_node = &*i;
					}
				}
				goal_node = best_node;
			}
		}

		pf.short_all_nodes_size = all_nodes.size();

		pf.short_path.clear();
		pf.current_short_path_index = 0;
		for (auto* n = goal_node; n != start_node && pf.short_path.size() < 128; n = n->prev) {
			pf.short_path.push_front(n->pos);
		}
		if (pf.short_path.size() > 50) {
			pf.short_path[49] = pf.short_path.back();
			pf.short_path.resize(50);
		}
		for (auto* nr : move_to_region->walkable_neighbors) {
			if (nr == source_region) continue;
			nr->pathfinder_flag = 0;
		}
	}

bool state_functions::pathfinder_find_next_short_path(pathfinder& pf) const {
		++pf.current_long_path_index;
		if (pf.current_long_path_index >= pf.long_path.size()) return false;
		const regions_t::region* source_region = pf.long_path[pf.current_long_path_index];
		while (source_region != pf.source_region) {
			++pf.current_long_path_index;
			if (pf.current_long_path_index >= pf.long_path.size()) return false;
			source_region = pf.long_path[pf.current_long_path_index];
		}
		xy target = pf.destination;
		bool is_near_destination = true;
		if (pf.long_path.size() - pf.current_long_path_index > 3) {
			target = to_xy(pf.long_path[pf.current_long_path_index + 2]->center);
			is_near_destination = false;
		}
		const regions_t::region* target_region = nullptr;
		if (pf.current_long_path_index != pf.long_path.size() - 1) {
			target_region = pf.long_path[pf.current_long_path_index + 1];
		} else {
			if (source_region != pf.destination_region) {
				pf.destination = pathfinder_adjust_destination(source_region, pf.destination);
				pf.is_stuck = true;
				is_near_destination = true;
				target_region = nullptr;
			}
		}
		if (is_near_destination) {
			pf.target_unit = pf.u->move_target.unit;
			if (!pf.target_unit) {
				auto unit_bb = unit_bounding_box(pf.u, pf.destination);
				auto add = xy(game_st.max_unit_width / 2 + 1, game_st.max_unit_height / 2 + 1);
				rect search_bb = {pf.destination - add, pf.destination + add};
				for (unit_t* u : find_units_noexpand(search_bb)) {
					if (is_intersecting(unit_bb, unit_sprite_bounding_box(u))) {
						if (pathfinder_unit_can_collide_with(pf, u)) {
							pf.target_unit = u;
							break;
						}
					}
				}
			}
			if (pf.target_unit) {
				if (unit_is_special_beacon(pf.target_unit)) {
					pf.target_unit = nullptr;
				}
			}
			if (pf.target_unit) {
				pf.target_unit_bb = unit_sprite_inner_bounding_box(pf.target_unit);
				pf.target_unit_bb.from -= pf.u->unit_type->dimensions.to + xy(1, 1);
				pf.target_unit_bb.to += pf.u->unit_type->dimensions.from + xy(1, 1);
				bool is_goal = false;
				if (pf.source.x == pf.target_unit_bb.from.x || pf.source.x == pf.target_unit_bb.to.x) {
					if (pf.source.y >= pf.target_unit_bb.from.y && pf.source.y <= pf.target_unit_bb.to.y) {
						is_goal = true;
					}
				}
				if (pf.source.y == pf.target_unit_bb.from.y || pf.source.y == pf.target_unit_bb.to.y) {
					if (pf.source.x >= pf.target_unit_bb.from.x && pf.source.x <= pf.target_unit_bb.to.x) {
						is_goal = true;
					}
				}
				if (is_goal) {
					pf.short_path = { pf.source };
					pf.destination = pf.source;
					pf.current_short_path_index = 0;
					pf.destination_reached = true;
					pf.is_stuck = false;
					return true;
				}
			} else {
				pf.target_unit_bb = {{-32000, -32000}, {-32000, -32000}};
				auto adjusted_target = pathfinder_adjust_target_pos(pf.unit_bb, target);
				if (adjusted_target.first && adjusted_target.second != target) {
					target = adjusted_target.second;
					pf.destination = target;
				}
			}

		}
		pathfinder_find_short_path(pf, target, target_region);
		if (!pf.short_path.empty()) {
			xy last_path_pos = pf.short_path.back();
			if (pf.destination_reached) {
				if (is_near_destination || last_path_pos != target) pf.destination = last_path_pos;
				else pf.destination_reached = false;
			} else {
				if (!target_region) {
					pf.destination = last_path_pos;
					pf.destination_reached = true;
					pf.is_stuck = true;
				}
			}
			return true;
		} else return false;
	}

bool state_functions::path_progress(unit_t* u, xy to, const unit_t* consider_collision_with_unit, bool consider_collision_with_moving_units) {
		u_unset_movement_flag(u, 0x40);
		u_set_movement_flag(u, 0x10);
		pathfinder pf;
		pf.consider_collision_with_unit = consider_collision_with_unit;
		pf.consider_collision_with_moving_units = consider_collision_with_moving_units;
		bool find_new_path = true;
		if (u->path) {
			++u->path->current_short_path_index;
			if (u->path->current_short_path_index < u->path->short_path.size()) {
				find_new_path = false;
			} else {
				pf.u = u;
				pf.source = u->sprite->position;
				pf.destination = u->path->destination;
				pf.long_path = std::move(u->path->long_path);
				pf.full_long_path_size = u->path->full_long_path_size;
				pf.current_long_path_index = u->path->current_long_path_index;
				pf.short_path = std::move(u->path->short_path);
				pf.current_short_path_index = u->path->current_short_path_index;
				free_path(u->path);
				u->path = nullptr;
				if (pf.current_long_path_index + 1 < pf.long_path.size()) {
					if (pf.full_long_path_size == pf.long_path.size() || pf.current_long_path_index + 4 < pf.long_path.size()) {
						if (pf.source != pf.destination) {
							if (pathfinder_find(pf, true)) {
								if (!pf.long_path.empty() && !pf.short_path.empty()) find_new_path = false;
							}
						}
					}
				}
			}
		}
		if (find_new_path) {
			pf.u = u;
			pf.source = u->sprite->position;
			pf.destination = to;
			pathfinder_find(pf);
			if (pf.long_path.empty() || pf.short_path.empty()) return false;
		}
		path_t* path = u->path;
		if (!path) {
			if (pf.destination_reached) {
				if (to != pf.destination) {
					to = pf.destination;
					xy move_target = to;
					auto* move_target_unit = u->move_target.unit;
					if (move_target_unit && u_movement_flag(move_target_unit, 2)) {
						fp8 halt_distance = unit_halt_distance(u);
						xy pos = move_target_unit->sprite->position + to_xy(direction_xy(move_target_unit->next_velocity_direction, halt_distance * 3));
						if (is_in_map_bounds(pos)) move_target = pos;
					}
					set_flingy_move_target(u, move_target);
					u->move_target.unit = move_target_unit;
					u_set_status_flag(u, unit_t::status_flag_immovable, pf.is_stuck);
				}
			}

			if ((pf.long_path.size() + pf.short_path.size() * 2 + 2 - 1) / 2 * 2 > 48) {
				if (pf.short_path.size() >= 24) {
					pf.short_path.resize(23);
					pf.long_path.resize(1);
				} else {
					pf.long_path.resize((24 - pf.short_path.size()) * 2);
				}
			}
			path = new_path();
			if (!path) return false;
			path->delay = 0;
			path->creation_frame = st.current_frame;
			path->state_flags = 0;
			path->long_path = std::move(pf.long_path);
			path->full_long_path_size = pf.full_long_path_size;
			path->current_long_path_index = std::min(pf.current_long_path_index, path->long_path.size());
			path->short_path = std::move(pf.short_path);
			path->current_short_path_index = 0;

			path->source = u->sprite->position;
			path->destination = to;

			u->path = path;
		}
		path->next = path->short_path.at(path->current_short_path_index);
		if (path->next == u->move_target.pos) u_unset_movement_flag(u, 0x10);
		else if (xy_length(path->destination - path->next) < 16) u_set_movement_flag(u, 0x40);
		return true;
	}

bool state_functions::movement_UM_CheckIllegal(unit_t* u, execute_movement_struct& ems) {
		u_unset_status_flag(u, unit_t::status_flag_collision);
		auto check_illegal = [&]() {
			if (!u_ground_unit(u)) return false;
			bool blocked;
			unit_t* blocking_unit;
			std::tie(blocked, blocking_unit) = is_blocked(u, u->sprite->position);
			if (!blocked) return false;
			if (u_order_not_interruptible(u) || u_iscript_nobrk(u) || u_movement_flag(u, 8)) {
				u_set_status_flag(u, unit_t::status_flag_collision);
				return false;
			}
			xy move_to = u->sprite->position;

			if (unit_type_can_fit_at(u->unit_type, move_to)) {
				if (blocking_unit) {
					check_unit_movement_terrain_collision(u, xy());
					auto find_move_to = [&]() {
						bool other_unit_is_moving = false;
						if (u_can_move(blocking_unit) && (!unit_is_at_move_target(blocking_unit) || blocking_unit->movement_state == movement_states::UM_CheckIllegal || blocking_unit->movement_state == movement_states::UM_MoveToLegal)) {
							other_unit_is_moving = true;
							if (lcg_rand(50, 0, 31) < 24) return;
						} else {
							auto super_bb = [&](const unit_t* a, const unit_t* b) {
								rect r = unit_sprite_inner_bounding_box(a);
								r.from.x -= b->unit_type->dimensions.to.x + 1;
								r.from.y -= b->unit_type->dimensions.to.y + 1;
								r.to.x += b->unit_type->dimensions.from.x + 1;
								r.to.y += b->unit_type->dimensions.from.y + 1;
								return r;
							};

							std::array<rect, 4> initial_rects;
							rect initial_rect = super_bb(blocking_unit, u);
							initial_rects.fill(initial_rect);
							initial_rects[0].to.y = initial_rect.from.y;
							initial_rects[1].from.x = initial_rect.to.x;
							initial_rects[2].from.y = initial_rect.to.y;
							initial_rects[3].to.x = initial_rect.from.x;

							auto find_rects = [&](const auto& rects, rect bounds) {
								static_vector<rect, 4> r;
								for (auto v : rects) {
									if (this->get_unique_sided_positions_within_bounds(v.from, v.to, bounds)) {
										r.emplace_back(v.from, v.to);
									}
								}
								return r;
							};

							auto vec = find_rects(initial_rects, u->terrain_no_collision_bounds);

							rect find_bb = initial_rect;
							find_bb.from.x -= u->unit_type->dimensions.from.x;
							find_bb.from.y -= u->unit_type->dimensions.from.y;
							find_bb.to.x += u->unit_type->dimensions.to.x;
							find_bb.to.y += u->unit_type->dimensions.to.y;
							for (const unit_t* n : find_units_noexpand(find_bb)) {
								if (pathfinder_unit_can_collide_with(u, n, nullptr, true)) {
									auto bounds = super_bb(n, u);
									vec = find_rects(vec, bounds);
								}
							}

							xy best_pos = u->sprite->position;
							int best_distance = 9999;
							for (auto& v : vec) {
								xy pos = u->sprite->position;
								if (pos.x > v.to.x) {
									pos.x = v.to.x;
								} else if (pos.x < v.from.x) {
									pos.x = v.from.x;
								}
								if (pos.y > v.to.y) {
									pos.y = v.to.y;
								} else if (pos.y < v.from.y) {
									pos.y = v.from.y;
								}
								int distance = xy_length(pos - u->sprite->position);
								if (distance < best_distance) {
									best_distance = distance;
									best_pos = pos;
								}
							}
							if (best_distance != 9999) {
								if (unit_type_can_fit_at(u->unit_type, best_pos) && !is_blocked(u, best_pos).first && is_reachable(u->sprite->position, best_pos)) {
									move_to = best_pos;
									return;
								}
							}
						}
						direction_t dir = u->next_velocity_direction + 16_dir * lcg_rand(50, -3, 3);
						fp8 length = fp8::integer(lcg_rand(50, 2, 4) * 4);
						if (!other_unit_is_moving && u_grounded_building(blocking_unit)) length *= 3;
						move_to = u->sprite->position + to_xy(direction_xy(dir, length));
						if (!is_blocked(u, move_to).first && is_reachable(u->sprite->position, move_to)) {
							return;
						}
						if (xy_length(u->move_target.pos - u->sprite->position) <= 32 || lcg_rand(50, 0, 31) >= 24) {
							move_to = u->sprite->position;
							move_to.x += 16 * lcg_rand(50, -2, 2);
							move_to.y += 16 * lcg_rand(50, -2, 2);
						} else {
							dir = xy_direction(u->move_target.pos - u->sprite->position) + 16_dir * lcg_rand(50, -1, 1);
							length = fp8::integer(8 + lcg_rand(50, 0, 2) * 4);
							if (!other_unit_is_moving && u_grounded_building(blocking_unit)) length *= 3;
							move_to = u->sprite->position + to_xy(direction_xy(dir, length));
						}
						if (!is_in_inner_map_bounds(unit_inner_bounding_box(u, move_to)) || !is_reachable(u->sprite->position, move_to)) {
							move_to = u->sprite->position;
						} else {
							auto is_blocked_r = is_blocked(u, move_to);
							if (is_blocked_r.first) {
								if (!is_blocked_r.second) {
									move_to = u->sprite->position;
								} else if (other_unit_is_moving && !u_can_move(is_blocked_r.second)) {
									move_to = u->sprite->position;
								}
							}
						}
					};
					find_move_to();
				}
			} else {
				auto* r = get_region_at(u->sprite->position);
				if (r->walkable()) {
					direction_t dir = xy_direction(to_xy(r->center) - u->sprite->position) + 16_dir * lcg_rand(50, -2, 2);
					fp8 length = fp8::integer(lcg_rand(50, 2, 4) * 8);
					fp8 center_length = fp8::integer(xy_length(to_xy(r->center) - u->sprite->position));
					if (length > center_length - 1_fp8) length = center_length - 1_fp8;
					move_to = u->sprite->position + to_xy(direction_xy(dir, length));
					if (!is_reachable(u->sprite->position, move_to)) move_to = u->sprite->position;
				} else {
					int best_distance = std::numeric_limits<int>::max();
					regions_t::region* best_region = nullptr;
					xy last_center_pos;
					for (auto* n : r->walkable_neighbors) {
						last_center_pos = to_xy(n->center);
						int distance = xy_length(to_xy(n->center) - u->sprite->position);
						if (distance < best_distance) {
							best_distance = distance;
							best_region = n;
						}
					}
					if (best_region) {
						direction_t dir;
						bool maybe_outside = false;
						if (u->sprite->position.x + 32 < best_region->area.from.x) maybe_outside = true;
						if (u->sprite->position.x - 32 >= best_region->area.to.x) maybe_outside = true;
						if (u->sprite->position.y + 32 < best_region->area.from.y) maybe_outside = true;
						if (u->sprite->position.y - 32 >= best_region->area.to.y) maybe_outside = true;
						if (maybe_outside) {
							// bug? seems like it should be best_region->center, not last_center_pos
							dir = xy_direction(last_center_pos - u->sprite->position);
							move_to = u->sprite->position + to_xy(direction_xy(dir, 64));
						} else {
							move_to = pathfinder_adjust_destination(best_region, u->sprite->position);
							if (move_to == u->sprite->position) move_to = u->sprite->position - xy(0, 64);
						}
					} else {
						if (!r->non_walkable_neighbors.empty()) {
							size_t random_index = lcg_rand(50, 0, (int)r->non_walkable_neighbors.size() - 1);
							auto* n = r->non_walkable_neighbors[random_index];
							int length = xy_length(to_xy(n->center) - u->sprite->position);
							if (length > 64) length = 64;
							direction_t dir = xy_direction(to_xy(n->center) - u->sprite->position);
							move_to = u->sprite->position + to_xy(direction_xy(dir, length));
						}
					}
				}
			}

			move_to = restrict_move_target_to_valid_bounds(u, move_to);
			if (move_to != u->sprite->position) {
				free_path(u);
				if (unit_is_at_move_target(u) || u->movement_flags & 4) {
					set_unit_move_target(u, move_to);
				} else {
					set_next_target_waypoint(u, move_to);
					if (u->next_movement_waypoint != move_to) {
						u->next_movement_waypoint = move_to;
						u_set_movement_flag(u, 1);
					}
				}
				u->path = create_single_step_path(u->sprite->position, move_to);
				u->terrain_no_collision_bounds = {};
				return true;
			} else {
				u_set_status_flag(u, unit_t::status_flag_collision);
				return false;
			}
		};
		if (check_illegal()) {
			u->pathing_flags |= 2;
			u->movement_state = movement_states::UM_MoveToLegal;
			return false;
		} else {
			u->pathing_flags &= ~(2 | 4);
			if (unit_is_at_move_target(u) || u_movement_flag(u, 4)) {
				u->movement_state = movement_states::UM_AtRest;
			} else {
				u->movement_state = movement_states::UM_AnotherPath;
			}
			return true;
		}
	}

bool state_functions::movement_UM_FollowPath(unit_t* u, execute_movement_struct& ems) {
		if (unit_update_path_movement_state(u, true)) return true;
		if (!unit_path_to(u, u->move_target.pos, st.consider_collision_with_unit_bug)) {
			u->movement_state = movement_states::UM_AnotherPath;
			return true;
		}
		fp8 speed = u->next_speed;
		update_unit_movement_values(u, ems);
		if (u->flingy_movement_type == 0) speed = u->current_speed;
		const unit_t* collision_unit = nullptr;
		collision_unit = check_ground_unit_movement_unit_collision(u, ems);
		if (collision_unit) {
			bool fix_collision = false;
			if (check_unit_movement_terrain_collision(u, ems)) fix_collision = true;
			else if (u->velocity.x < 32_fp8 && u->velocity.y < 32_fp8) fix_collision = true;
			else if (ems.speed != u->current_speed) fix_collision = true;
			else {
				auto pos = ems.position;
				auto exact_pos = ems.exact_position;
				ems.exact_position = u->exact_position + u->velocity / 2;
				ems.position = to_xy(ems.exact_position);
				if (check_unit_movement_unit_collision(u, ems)) {
					ems.exact_position = u->exact_position + u->velocity / 4;
					ems.position = to_xy(ems.exact_position);
					if (check_unit_movement_unit_collision(u, ems)) {
						ems.position = pos;
						ems.exact_position = exact_pos;
						fix_collision = true;
					}
				}
			}
			if (fix_collision) {
				u->path->last_collision_unit = get_unit_id(collision_unit);
				u->path->last_collision_speed = speed;
				u->movement_state = movement_states::UM_FixCollision;
				return true;
			}
		} else {
			if (check_unit_movement_terrain_collision(u, ems)) {
				u->path->last_collision_speed = speed;
				u->movement_state = movement_states::UM_FixTerrain;
				return true;
			}
		}
		if (u->sprite->position != ems.position) {
			if (u->pathing_collision_counter) {
				if (u->pathing_collision_counter > 2) u->pathing_collision_counter = 2;
				else --u->pathing_collision_counter;
			}
		}
		finish_unit_movement(u, ems);
		if (unit_is_at_move_target(u)) {
			u->movement_state = movement_states::UM_AtMoveTarget;
		} else {
			if (u->path) {
				if (u->path->delay) --u->path->delay;
				else {
					u->path->delay = 30;
					u->movement_state = movement_states::UM_ScoutPath;
				}
			}
		}
		return false;
	}

bool state_functions::movement_UM_FixCollision(unit_t* u, execute_movement_struct& ems) {
		if (unit_update_path_movement_state(u, false)) return true;
		if (u->pathing_collision_counter < 255) ++u->pathing_collision_counter;
		const unit_t* collision_unit = get_unit(u->path->last_collision_unit);
		if (!collision_unit || us_hidden(collision_unit) || !unit_can_collide_with(u, collision_unit)) {
			u->movement_state = movement_states::UM_FollowPath;
			return false;
		}
		direction_t slide_free_direction;
		int state = 1;
		if (!u->move_target.unit || !is_intersecting(unit_sprite_bounding_box(unit_main_unit(u)), unit_sprite_bounding_box(u->move_target.unit))) {
			if (is_intersecting(unit_sprite_inner_bounding_box(collision_unit), unit_inner_bounding_box(u, u->move_target.pos))) {
				if (collision_unit->pathing_collision_counter >= 30) state = u->move_target.unit ? 3 : 2;
				else if (is_intersecting(unit_inner_bounding_box(collision_unit, collision_unit->move_target.pos), unit_inner_bounding_box(u, u->move_target.pos))) {
					state = u->move_target.unit ? 3 : 2;
				}
			} else {
				if (!is_intersecting(unit_sprite_inner_bounding_box(collision_unit), unit_inner_bounding_box(u, u->next_movement_waypoint))) {
					if (u_movement_flag(collision_unit, 2)) {
						auto index = direction_index(collision_unit->next_velocity_direction);
						switch (cardinal_direction_from_to(u, collision_unit)) {
						case 0:
							if (index <= 64 || index >= 192) state = 6;
							break;
						case 1:
							if (index <= 128) state = 6;
							break;
						case 2:
							if (index >= 64 && index <= 192) state = 6;
							break;
						case 3:
							if (index == 0 || index >= 128) state = 6;
							break;
						}
						if (state == 1) {
							if (collision_unit->pathing_collision_counter <= 2) {
								if (!unit_is_at_move_target(collision_unit)) {
									if (collision_unit->movement_state == movement_states::UM_FollowPath || collision_unit->movement_state == movement_states::UM_ScoutPath) {
										state = 6;
									} else if (collision_unit->movement_state != movement_states::UM_WaitFree) {
										state = 4;
									}
								}
							}
						}
					}
					if (state == 1) {
						if (collision_get_slide_free_direction(u, collision_unit, slide_free_direction)) state = 7;
						else state = 5;
					}
				}
				if (state == 1) {
					if (collision_unit->pathing_collision_counter >= 30) state = 3;
					else if (is_intersecting(unit_inner_bounding_box(collision_unit, collision_unit->move_target.pos), unit_inner_bounding_box(u, u->next_movement_waypoint))) {
						state = 3;
					}
				}
			}
			if (state == 1) {
				direction_t collision_dir = xy_direction(collision_unit->sprite->position - u->sprite->position);
				direction_t cmp_dir = 0_dir;
				auto index = direction_index(collision_unit->next_velocity_direction);
				if (index < 32) cmp_dir = 0_dir;
				else if (index < 96) cmp_dir = 64_dir;
				else if (index < 160) cmp_dir = -128_dir;
				else if (index < 224) cmp_dir = -64_dir;
				if (fp8::extend(cmp_dir - collision_dir).abs() > 64_fp8) {
					state = 4;
				} else {
					state = 6;
				}
			}
		}
		if (st.current_frame - u->path->creation_frame >= 7 || state < 3 || state > 5) {
			switch (state) {
			case 1:
				set_unit_immovable(u);
				u_unset_status_flag(u, unit_t::status_flag_immovable);
				u->movement_state = movement_states::UM_AtMoveTarget;
				break;
			case 2:
				set_unit_immovable(u);
				u->movement_state = movement_states::UM_AtMoveTarget;
				break;
			case 3:
				u->movement_state = movement_states::UM_Repath;
				break;
			case 4:
				u->movement_state = movement_states::UM_RepathMovers;
				break;
			case 5:
				u->movement_state = movement_states::UM_TurnAndStart;
				set_next_speed(u, 0_fp8);
				break;
			case 6:
				u->movement_state = movement_states::UM_WaitFree;
				break;
			case 7:
				u->path->slide_free_direction = slide_free_direction;
				u->movement_state = movement_states::UM_SlidePrep;
				break;
			case 8:
				u->movement_state = movement_states::UM_GetFree;
				break;
			}
		} else {
			update_unit_pathing_collision(u);
		}
		return false;
	}

bool state_functions::execute_movement(unit_t* u) {
		execute_movement_struct ems;
		ems.refresh_vision = update_tiles;

		while (true) {
			bool cont = false;
			switch (u->movement_state) {
			case movement_states::UM_Init:
				cont = movement_UM_Init(u, ems);
				break;
			case movement_states::UM_InitSeq:
				cont = movement_UM_InitSeq(u, ems);
				break;
			case movement_states::UM_Lump:
				cont = movement_UM_Lump(u, ems);
				break;
			case movement_states::UM_Turret:
				cont = movement_UM_Turret(u, ems);
				break;
			case movement_states::UM_Bunker:
				cont = movement_UM_Bunker(u, ems);
				break;
			case movement_states::UM_BldgTurret:
				cont = movement_UM_BldgTurret(u, ems);
				break;
			case movement_states::UM_Hidden:
				cont = movement_UM_Hidden(u, ems);
				break;
			case movement_states::UM_Flyer:
				cont = movement_UM_Flyer(u, ems);
				break;

			case movement_states::UM_AtRest:
				cont = movement_UM_AtRest(u, ems);
				break;
			case movement_states::UM_Dormant:
				cont = movement_UM_Dormant(u, ems);
				break;
			case movement_states::UM_AtMoveTarget:
				cont = movement_UM_AtMoveTarget(u, ems);
				break;
			case movement_states::UM_CheckIllegal:
				cont = movement_UM_CheckIllegal(u, ems);
				break;
			case movement_states::UM_MoveToLegal:
				cont = movement_UM_MoveToLegal(u, ems);
				break;
			case movement_states::UM_LumpWannabe:
				cont = movement_UM_LumpWannabe(u, ems);
				break;
			case movement_states::UM_FailedPath:
				cont = movement_UM_FailedPath(u, ems);
				break;
			case movement_states::UM_RetryPath:
				cont = movement_UM_RetryPath(u, ems);
				break;
			case movement_states::UM_StartPath:
				cont = movement_UM_StartPath(u, ems);
				break;
			case movement_states::UM_UIOrderDelay:
				cont = movement_UM_UIOrderDelay(u, ems);
				break;
			case movement_states::UM_TurnAndStart:
				cont = movement_UM_TurnAndStart(u, ems);
				break;
			case movement_states::UM_FaceTarget:
				cont = movement_UM_FaceTarget(u, ems);
				break;
			case movement_states::UM_NewMoveTarget:
				cont = movement_UM_NewMoveTarget(u, ems);
				break;
			case movement_states::UM_AnotherPath:
				cont = movement_UM_AnotherPath(u, ems);
				break;
			case movement_states::UM_Repath:
				cont = movement_UM_Repath(u, ems);
				break;
			case movement_states::UM_RepathMovers:
				cont = movement_UM_RepathMovers(u, ems);
				break;
			case movement_states::UM_FollowPath:
				cont = movement_UM_FollowPath(u, ems);
				break;
			case movement_states::UM_ScoutPath:
				cont = movement_UM_ScoutPath(u, ems);
				break;
			case movement_states::UM_FixCollision:
				cont = movement_UM_FixCollision(u, ems);
				break;
			case movement_states::UM_WaitFree:
				cont = movement_UM_WaitFree(u, ems);
				break;
			case movement_states::UM_GetFree:
				cont = movement_UM_GetFree(u, ems);
				break;
			case movement_states::UM_SlidePrep:
				cont = movement_UM_SlidePrep(u, ems);
				break;
			case movement_states::UM_SlideFree:
				cont = movement_UM_SlideFree(u, ems);
				break;
			case movement_states::UM_ForceMoveFree:
				cont = movement_UM_ForceMoveFree(u, ems);
				break;
			case movement_states::UM_FixTerrain:
				cont = movement_UM_FixTerrain(u, ems);
				break;
			case movement_states::UM_TerrainSlide:
				cont = movement_UM_TerrainSlide(u, ems);
				break;

			default:
				error("fixme: movement state %d\n", u->movement_state);
			}
			if (!cont) break;
		}
		return ems.refresh_vision;
	}

void state_functions::execute_hidden_unit_main_order(unit_t* u) {
		switch (u->order_type->id) {
		case Orders::Die:
			order_Die(u);
			return;
		case Orders::PlayerGuard:
		case Orders::TurretGuard:
		case Orders::TurretAttack:
		case Orders::EnterTransport:
			set_unit_order(u, get_order_type(u_in_bunker(u) ? Orders::BunkerGuard : Orders::Nothing));
			return;
		case Orders::UnusedPowerup:
			error("hidden UnusedPowerup");
			return;
		case Orders::Nothing:
			return;
		case Orders::NothingWait:
			return;
		case Orders::InfestingCommandCenter:
			order_InfestingCommandCenter(u);
			return;
		case Orders::HarvestGas:
			order_HarvestGas(u);
			return;
		case Orders::PowerupIdle:
			error("hidden PowerupIdle");
			return;
		case Orders::NukeLaunch:
			order_NukeLaunch(u);
			return;
		case Orders::ResetCollision:
			order_ResetCollision(u);
			return;
		case Orders::ResetHarvestCollision:
			order_ResetHarvestCollision(u);
			return;
		case Orders::Neutral:
			return;
		case Orders::MedicIdle:
			return;
		case Orders::MedicHeal:
			return;
		default:
			break;
		}
		if (u->order_process_timer) {
			--u->order_process_timer;
			return;
		}
		u->order_process_timer = 8;
		switch (u->order_type->id) {
		case Orders::BunkerGuard:
			order_hidden_BunkerGuard(u);
			break;
		case Orders::EnterTransport:
			error("hidden EnterTransport");
			break;
		case Orders::ComputerAI:
			error("hidden ComputerAI");
			break;
		case Orders::RescuePassive:
			error("hidden RescuePassive");
			break;
		default:
			break;
		}
	}

void state_functions::update_units() {
		--st.order_timer_counter;
		if (!st.order_timer_counter) {
			st.order_timer_counter = 150;
			int v = 0;
			for (unit_t* u : ptr(st.visible_units)) {
				u->order_process_timer = v;
				++v;
				if (v == 8) v = 0;
			}
		}
		--st.secondary_order_timer_counter;
		if (!st.secondary_order_timer_counter) {
			st.secondary_order_timer_counter = 300;
			int v = 0;
			for (unit_t* u : ptr(st.visible_units)) {
				u->secondary_order_timer = v;
				++v;
				if (v == 30) v = 0;
			}
		}

		update_disruption_web();

		for (auto i = st.dead_units.begin(); i != st.dead_units.end();) {
			unit_t* u = &*i++;
			iscript_flingy = u;
			iscript_unit = u;
			update_dead_unit(u);
		}

		for (unit_t* u : ptr(st.visible_units)) {
			iscript_flingy = u;
			iscript_unit = u;
			update_unit_movement(u);
		}

		if (update_tiles) {
			for (unit_t* u : ptr(st.map_revealer_units)) {
				refresh_unit_vision(u);
			}
		}

		for (unit_t* u : ptr(st.visible_units)) {
			update_unit_sprite(u);
			if (u_cloaked(u) || u_requires_detector(u)) {
				u->cloak_counter = 0;
				if (u->secondary_order_timer) --u->secondary_order_timer;
				else {
					update_unit_detected_flags(u);
					u->secondary_order_timer = 30;
				}
			}
		}

		for (auto i = st.visible_units.begin(); i != st.visible_units.end();) {
			unit_t* u = &*i++;
			iscript_flingy = u;
			iscript_unit = u;
			update_unit(u);
		}

		for (auto i = st.hidden_units.begin(); i != st.hidden_units.end();) {
			unit_t* u = &*i++;
			if (u_cloaked(u) || u_requires_detector(u)) u->cloak_counter = 0;
			iscript_flingy = u;
			iscript_unit = u;
			update_hidden_unit(u);
		}

		for (auto i = st.cloaked_units.begin(); i != st.cloaked_units.end();) {
			unit_t* u = &*i++;
			if (u->cloak_counter == 0) {
				st.cloaked_units.remove(*u);
				u->cloaked_unit_link = {nullptr, nullptr};
				u_unset_status_flag(u, unit_t::status_flag_passively_cloaked);
				decloak_unit(u);
			} else {
				if (!u_burrowed(u) && u->secondary_order_type->id == Orders::Cloak && u->cloak_counter == 1 && u_passively_cloaked(u)) {
					u_unset_status_flag(u, unit_t::status_flag_passively_cloaked);
				}
				if (!u_requires_detector(u)) cloak_unit(u);
			}
		}

		if (st.update_psionic_matrix) update_psionic_matrix();

		st.recent_lurker_hit_current_index = (st.recent_lurker_hit_current_index + 1) % st.recent_lurker_hits.size();
		st.recent_lurker_hits[st.recent_lurker_hit_current_index].clear();

		for (auto i = st.map_revealer_units.begin(); i != st.map_revealer_units.end();) {
			unit_t* u = &*i++;
			iscript_flingy = u;
			iscript_unit = u;
			update_unit(u);
		}

		iscript_flingy = nullptr;
		iscript_unit = nullptr;
	}

void state_functions::process_triggers() {
		int timer_step = 42;

		for (size_t i = 0; i != 12; ++i) {
			if (!st.trigger_waiting[i]) continue;
			auto& t = st.trigger_wait_timers[i];
			if (t == -1) continue;
			if (t < timer_step) {
				t = 0;
				st.trigger_waiting[i] = false;
				st.trigger_timer = 0;
			} else {
				t -= timer_step;
			}
		}

		if (st.trigger_timer) {
			--st.trigger_timer;
			return;
		}
		st.trigger_timer = 30;

		execute_trigger_struct ets;

		bool any_triggers_executed = false;
		for (int i : active_players()) {
			for (auto& rt : st.running_triggers[i]) {
				if (rt.flags & 8) continue;
				auto& t = *rt.t;
				bool execute_now = true;
				if (~rt.flags & 1) {
					for (auto& c : t.conditions) {
						if (c.type == 0) break;
						if (!test_trigger_condition(c, i)) {
							execute_now = false;
							break;
						}
					}
				}
				if (execute_now) {
					rt.current_action_index = 0;
					execute_trigger(ets, i, rt, t);
					any_triggers_executed = true;
				}
			}
		}

		if (any_triggers_executed) {
			int winners = 0;
			for (int p : active_players()) {
				if (player_won(p)) {
					++winners;
				}
			}
			if (winners) {
				for (int p : active_players()) {
					if (ets.victory_state[p] == 0) ets.victory_state[p] = 2;
				}
				int initially_active_count = 0;
				for (auto& v : st.players) {
					if (v.initially_active) ++initially_active_count;
				}
				if (winners == initially_active_count) {
					for (auto& v : st.players) {
						if (v.initially_active) ets.victory_state.at(&v - st.players.data()) = 5;
					}
				}
			}
			for (int i = 0; i != 8; ++i) {
				int s = ets.victory_state[i];
				if (s != st.players[i].victory_state) {
					st.players[i].victory_state = s;
					on_victory_state(i, s);
					if (s == 2) {
						on_player_eliminated(i);
						remove_player(i);
					}
				}
				if (s && s != 4) {
					st.running_triggers[i].clear();
				}
			}
		}
	}

void state_functions::bullet_hit(bullet_t* b) {
		switch (b->weapon_type->hit_type) {
		case weapon_type_t::hit_type_none:
			break;
		case weapon_type_t::hit_type_normal:
			if (b->bullet_target && ~b->hit_flags & 1) {
				int div = 1;
				if (b->weapon_type->bullet_type == weapon_type_t::bullet_type_bounce) {
					int bounces = 2 - b->remaining_bounces;
					for (int i = 0; i < bounces; ++i) {
						div *= 3;
					}
				}
				bullet_deal_damage(b, b->bullet_target, div);
			}
			break;
		case weapon_type_t::hit_type_radial_splash:
		case weapon_type_t::hit_type_enemy_splash:
		case weapon_type_t::hit_type_nuclear_missile:
			if (b->weapon_type->id == WeaponTypes::Subterranean_Spines) {
				for (unit_t* target : find_units(square_at(b->sprite->position, b->weapon_type->outer_splash_radius))) {
					if (target == b->bullet_owner_unit) continue;
					if (target->owner == b->owner) continue;
					if (!weapon_can_target_unit(b->weapon_type, target)) continue;
					if (unit_distance_to(target, b->sprite->position) > b->weapon_type->inner_splash_radius) continue;
					if (b->bullet_owner_unit) {
						bool found = false;
						for (auto& arr : st.recent_lurker_hits) {
							if (std::find(arr.begin(), arr.end(), std::make_pair(b->bullet_owner_unit->index, target->index)) != arr.end()) {
								found = true;
								break;
							}
						}
						if (found) continue;
						auto& arr = st.recent_lurker_hits[st.recent_lurker_hit_current_index];
						if (arr.size() != 16) {
							arr.emplace_back(b->bullet_owner_unit->index, target->index);
						}
					}
					bullet_deal_damage(b, target);
				}
			} else {
				bullet_deal_splash_damage<false>(b);
			}
			break;
		case weapon_type_t::hit_type_lockdown:
			if (b->bullet_target && !unit_dying(b->bullet_target)) lockdown_unit(b->bullet_target);
			break;
		case weapon_type_t::hit_type_parasite:
			if (b->bullet_target && !unit_dying(b->bullet_target)) {
				play_sound(921, b->bullet_target);
				parasite_unit(b->bullet_target, b->owner);
			}
			break;
		case weapon_type_t::hit_type_broodlings:
			if (b->bullet_target && b->bullet_owner_unit && !unit_dying(b->bullet_target)) spawn_broodlings(b->bullet_target, b->bullet_owner_unit);
			break;
		case weapon_type_t::hit_type_emp_shockwave:
			emp_shockwave(b->sprite->position, b->bullet_owner_unit);
			break;
		case weapon_type_t::hit_type_irradiate:
			if (b->bullet_target && !unit_dying(b->bullet_target)) {
				play_sound(351, b->bullet_target);
				irradiate_unit(b->bullet_target, b->bullet_owner_unit, b->owner);
			}
			break;
		case weapon_type_t::hit_type_ensnare:
			ensnare(b->sprite->position, b->bullet_owner_unit);
			break;
		case weapon_type_t::hit_type_plague:
			plague(b->bullet_target_pos, b->bullet_owner_unit);
			break;
		case weapon_type_t::hit_type_stasis_field:
			if (b->bullet_target_pos != xy()) stasis_field(b->bullet_target_pos, b->bullet_owner_unit);
			break;
		case weapon_type_t::hit_type_dark_swarm:
			dark_swarm(b->bullet_target_pos, b->owner);
			break;
		case weapon_type_t::hit_type_yamato_gun:
			if (b->bullet_target) bullet_deal_damage(b, b->bullet_target);
			break;
		case weapon_type_t::hit_type_restoration:
			if (b->bullet_target) {
				play_sound(998, b->bullet_target);
				restore_unit(b->bullet_target);
			}
			break;
		case weapon_type_t::hit_type_optical_flare:
			if (b->bullet_target && !unit_dying(b->bullet_target)) blind_unit(b->bullet_target, b->owner);
			break;
		case weapon_type_t::hit_type_air_splash:
			bullet_deal_splash_damage<true>(b);
			break;
		case weapon_type_t::hit_type_consume:
			if (b->bullet_target && b->bullet_owner_unit && !unit_dying(b->bullet_target)) consume_unit(b->bullet_target, b->bullet_owner_unit);
			break;
		case weapon_type_t::hit_type_disruption_web:
			disruption_web(b->bullet_target_pos, b->owner);
			break;
		case weapon_type_t::hit_type_corrosive_acid:
			if (b->bullet_target && ~b->hit_flags & 1) {
				bullet_deal_damage(b, b->bullet_target);
				if (~b->hit_flags & 2) {
					add_acid_spore(b->sprite->position, b->owner);
				}
			}
			break;
		case weapon_type_t::hit_type_maelstrom:
			if (b->bullet_target_pos != xy()) maelstrom(b->bullet_target_pos, b->bullet_owner_unit);
			break;
		default: error("unknown bullet hit type %d", b->weapon_type->hit_type);
		}
	}

bool state_functions::initialize_bullet(bullet_t* b, const weapon_type_t* weapon_type, unit_t* source_unit, xy pos, int owner, direction_t heading) {
		const flingy_type_t* flingy_type = weapon_type->flingy;
		if (!flingy_type) error("attempt to create bullet with null flingy");
		if (!initialize_flingy(b, flingy_type, pos, owner, heading)) return false;

		b->movement_flags |= 8;
		b->bullet_state = 0;
		b->bullet_target = nullptr;
		b->order_signal = 0;
		b->weapon_type = weapon_type;
		b->remaining_time = weapon_type->lifetime;
		b->hit_flags = 0;
		b->remaining_bounces = 0;
		b->owner = owner;

		if (weapon_type->bullet_heading_offset != 0_dir) {
			bool clockwise;
			if (source_unit == st.prev_bullet_source_unit) clockwise = !st.prev_bullet_heading_offset_clockwise;
			else clockwise = lcg_rand(0) & 1;
			direction_t heading_offset = weapon_type->bullet_heading_offset;
			if (!clockwise) heading_offset = -heading_offset;
			b->next_velocity_direction += heading_offset;
			b->heading = b->next_velocity_direction;
			st.prev_bullet_source_unit = source_unit;
			st.prev_bullet_heading_offset_clockwise = clockwise;
		}

		unit_t* bullet_owner_unit = source_unit;
		if (ut_turret(source_unit)) bullet_owner_unit = source_unit->subunit;
		if (unit_is(source_unit, UnitTypes::Protoss_Scarab)) bullet_owner_unit = source_unit->fighter.parent;
		b->bullet_owner_unit = bullet_owner_unit;

		if (u_hallucination(source_unit)) b->hit_flags |= 2;
		b->prev_bounce_unit = nullptr;

		unit_t* target_unit = source_unit->order_target.unit;
		xy target_pos;
		if (target_unit) {
			b->sprite->elevation_level = target_unit->sprite->elevation_level + 1;
			b->bullet_target = target_unit;
			target_pos = target_unit->sprite->position;
		} else {
			b->sprite->elevation_level = source_unit->sprite->elevation_level + 1;
			b->bullet_target = nullptr;
			target_pos = source_unit->order_target.pos;
		}
		switch (weapon_type->bullet_type) {
		case weapon_type_t::bullet_type_fly:
		case weapon_type_t::bullet_type_follow_target:
		case weapon_type_t::bullet_type_bounce:
			if (weapon_type->bullet_type == weapon_type_t::bullet_type_bounce) b->remaining_bounces = 3;
			if (target_unit && bullet_owner_unit && fp8::from_raw(lcg_rand(1) & 0xff) <= unit_target_miss_chance(bullet_owner_unit, target_unit)) {
				b->hit_flags |= 1;
				target_pos -= to_xy(direction_xy(heading, 30));
			}
			set_flingy_move_target(b, target_pos);
			break;
		case weapon_type_t::bullet_type_appear_at_target_unit:
		case weapon_type_t::bullet_type_appear_at_target_pos:
			if (target_unit && bullet_owner_unit && fp8::from_raw(lcg_rand(1) & 0xff) <= unit_target_miss_chance(bullet_owner_unit, target_unit)) {
				b->hit_flags |= 1;
				xy pos = b->sprite->position - to_xy(direction_xy(b->heading, 30));
				b->exact_position = to_xy_fp8(pos);
				b->position = pos;
				move_sprite(b->sprite, pos);
			}
			break;
		case weapon_type_t::bullet_type_persist_at_target_pos:
			b->exact_position = to_xy_fp8(target_pos);
			b->position = target_pos;
			move_sprite(b->sprite, target_pos);
			break;
		case weapon_type_t::bullet_type_appear_at_source_unit:
			break;
		case weapon_type_t::bullet_type_self_destruct:
			if (b->bullet_owner_unit) {
				u_set_status_flag(b->bullet_owner_unit, unit_t::status_flag_lifetime_expired);
				b->bullet_owner_unit->user_action_flags |= 4;
				kill_unit(b->bullet_owner_unit);
			}
			break;
		case weapon_type_t::bullet_type_attack_target_pos:
			b->hit_near_target_position_index = source_unit->next_hit_near_target_position_index;
			if (source_unit->next_hit_near_target_position_index == 13) source_unit->next_hit_near_target_position_index = 0;
			else ++source_unit->next_hit_near_target_position_index;
			set_flingy_move_target(b, target_pos + hit_near_target_positions[b->hit_near_target_position_index]);
			break;
		case weapon_type_t::bullet_type_extend_to_max_range:
			target_pos = source_unit->sprite->position + to_xy(direction_xy(b->heading, b->weapon_type->max_range + 20));
			set_flingy_move_target(b, target_pos);
			break;
		default: error("unknown bullet_type %d", weapon_type->bullet_type);
		}
		b->bullet_target_pos = target_pos;
		return true;
	}

bool state_functions::iscript_execute(image_t* image, iscript_state_t& state, bool noop, fp8* distance_moved, bool allow_main_image_destruction) {
		if (state.wait) {
			--state.wait;
			return true;
		}

		auto play_frame = [&](size_t frame_index) {
			if (image->frame_index_base == frame_index) return;
			image->frame_index_base = frame_index;
			update_image_frame_index(image);
		};

		auto add_image = [&](ImageTypes image_id, xy offset, int order) {
			const image_type_t* image_type = get_image_type(image_id);
			image_t* script_image = image;
			image_t* image = create_image(image_type, script_image->sprite, offset, order, script_image);
			if (!image) return (image_t*)nullptr;

			if (image->flags & image_t::flag_has_directional_frames) {
				size_t index = script_image->flags & image_t::flag_horizontally_flipped ? 32 - script_image->frame_index_offset : script_image->frame_index_offset;
				set_image_heading_by_index(image, index);
			}
			update_image_frame_index(image);
			if (iscript_unit && (u_burrowed(iscript_unit) || u_in_bunker(iscript_unit))) {
				if (!image_type->always_visible) {
					hide_image(image);
				} else if (image->modifier == 0) {
					if (script_image->modifier >= 2 && script_image->modifier <= 7) {
						set_image_modifier(image, script_image->modifier);
						image->modifier_data1 = script_image->modifier_data1;
						image->modifier_data2 = script_image->modifier_data2;
					}
				}
			}
			return image;
		};

		auto use_weapon = [&](unit_t* u, WeaponTypes weapon_id) {
			const weapon_type_t* weapon_type = get_weapon_type(weapon_id);
			if (!weapon_type->flingy) return;
			create_bullet(weapon_type, u, u->order_target.pos, u->owner, u->heading);
			if (weapon_type->bullet_count == 2) {
				create_bullet(weapon_type, u, u->order_target.pos, u->owner, u->heading);
			}
		};

		auto attack_with_weapon = [&](const weapon_type_t* weapon) {
			fire_weapon(iscript_unit, weapon);
			if (weapon->bullet_count == 2) fire_weapon(iscript_unit, weapon);
		};

		auto attack_with = [&](int weapon_n) {
			if (!iscript_unit->order_target.unit) return;
			auto* weapon = weapon_n == 1 ? unit_ground_weapon(iscript_unit) : unit_air_weapon(iscript_unit);
			if (!weapon) error("attack_with %d: null weapon", weapon_n);
			attack_with_weapon(weapon);
		};

		auto attack_with_forward_offset = [&](int weapon_n, int forward_offset) {
			if (!iscript_unit->order_target.unit) return;
			auto* weapon = weapon_n == 1 ? unit_ground_weapon(iscript_unit) : unit_air_weapon(iscript_unit);
			if (!weapon) error("attack_with %d: null weapon", weapon_n);
			fire_weapon(iscript_unit, weapon, forward_offset);
			if (weapon->bullet_count == 2) fire_weapon(iscript_unit, weapon, forward_offset);
		};

		const int* program_data = global_st.iscript.program_data.data();
		const int* p = program_data + state.program_counter;

		auto playsndrand = [&]() {
			int n = *p++;
			if (!noop) {
				int index = lcg_rand(4) % n;
				play_sound(p[index], image->sprite->position);
			}
			p += n;
		};

		while (true) {
			using namespace iscript_opcodes;
			size_t pc = p - program_data;
			if (pc == 0) error("iscript: program counter is null");
			int opc = *p++ - 0x808091;
			int a, b, c;
			switch (opc) {
			case opc_playfram:
				a = *p++;
				if (noop) break;
				play_frame(a);
				break;
			case opc_playframtile:
				a = *p++;
				if (noop) break;
				if ((size_t)a + game_st.tileset_index < image->grp->frames.size()) play_frame(a + game_st.tileset_index);
				break;
			case opc_sethorpos:
				a = *p++;
				if (noop) break;
				if (image->offset.x != a) {
					image->offset.x = a;
					image->flags |= image_t::flag_redraw;
				}
				break;
			case opc_setvertpos:
				a = *p++;
				if (noop) break;
				if (!iscript_unit || (!u_requires_detector(iscript_unit) && !u_cloaked(iscript_unit))) {
					if (image->offset.y != a) {
						image->offset.y = a;
						image->flags |= image_t::flag_redraw;
					}
				}
				break;
			case opc_setpos:
				a = *p++;
				b = *p++;
				if (noop) break;
				set_image_offset(image, xy(a, b));
				break;
			case opc_wait:
				state.wait = *p++ - 1;
				state.program_counter = p - program_data;
				return true;
			case opc_waitrand:
				a = *p++;
				b = *p++;
				if (noop) break;
				state.wait = a + ((lcg_rand(3) & 0xff) % (b - a + 1)) - 1;
				state.program_counter = p - program_data;
				return true;
			case opc_goto:
				p = program_data + *p;
				break;
			case opc_imgol:
			case opc_imgul:
				a = *p++;
				b = *p++;
				c = *p++;
				if (noop) break;
				add_image((ImageTypes)a, image->offset + xy(b, c), opc == opc_imgol ? image_order_above : image_order_below);
				break;
			case opc_imgolorig:
			case opc_switchul:
				a = *p++;
				if (noop) break;
				if (image_t* new_image = add_image((ImageTypes)a, xy(), opc == opc_imgolorig ? image_order_above : image_order_below)) {
					if (!i_flag(new_image, image_t::flag_uses_special_offset)) {
						i_set_flag(new_image, image_t::flag_uses_special_offset);
						update_image_special_offset(new_image);
					}
				}
				break;
			case opc_imgoluselo:
				a = *p++;
				b = *p++;
				c = *p++;
				if (noop) break;
				add_image((ImageTypes)a, get_image_lo_offset(image, (size_t)b, (size_t)c), image_order_above);
				break;

			case opc_sprol:
				a = *p++;
				b = *p++;
				c = *p++;
				if (noop) break;
				if (iscript_bullet && iscript_bullet->bullet_owner_unit && unit_is_goliath(iscript_bullet->bullet_owner_unit) && player_has_upgrade(iscript_bullet->bullet_owner_unit->owner, UpgradeTypes::Charon_Boosters)) {
					create_thingy_at_image(image, get_sprite_type(SpriteTypes::SPRITEID_Halo_Rockets_Trail), {b, c}, image->sprite->elevation_level + 1);
				} else {
					create_thingy_at_image(image, get_sprite_type((SpriteTypes)a), {b, c}, image->sprite->elevation_level + 1);
				}
				break;

			case opc_lowsprul:
				a = *p++;
				b = *p++;
				c = *p++;
				if (noop) break;
				create_thingy_at_image(image, get_sprite_type((SpriteTypes)a), {b, c}, 1);
				break;

			case opc_spruluselo:
				a = *p++;
				b = *p++;
				c = *p++;
				if (noop) break;
				if (auto* sprite = get_sprite_type((SpriteTypes)a)) {
					if (iscript_unit && (u_requires_detector(iscript_unit) || u_cloaked(iscript_unit)) && !sprite->image->always_visible) break;
					auto* t = create_thingy_at_image(image, sprite, {b, c}, image->sprite->elevation_level);
					if (t) set_sprite_images_heading_by_image_index(t->sprite, image);
				}
				break;
			case opc_sprul:
				a = *p++;
				b = *p++;
				c = *p++;
				if (noop) break;
				if (auto* sprite = get_sprite_type((SpriteTypes)a)) {
					if (iscript_unit && (u_requires_detector(iscript_unit) || u_cloaked(iscript_unit)) && !sprite->image->always_visible) break;
					auto* t = create_thingy_at_image(image, sprite, {b, c}, image->sprite->elevation_level - 1);
					if (t) set_sprite_images_heading_by_image_index(t->sprite, image);
				}
				break;
			case opc_sproluselo:
				a = *p++;
				b = *p++;
				if (noop) break;
				if (auto* sprite = get_sprite_type((SpriteTypes)a)) {
					auto* t = create_thingy_at_image(image, sprite, get_image_lo_offset(image, (size_t)b, 0), image->sprite->elevation_level + 1);
					if (t) set_sprite_images_heading_by_image_index(t->sprite, image);
				}
				break;
			case opc_end:
				if (noop) break;
				if (image == image->sprite->main_image && !allow_main_image_destruction) error("iscript_execute: main image not allowed to be destroyed here");
				state.program_counter = 0;
				destroy_image(image);
				return false;
			case opc_setflipstate:
				a = *p++;
				if (noop) break;
				if (i_flag(image, image_t::flag_horizontally_flipped) != (a != 0)) {
					i_set_flag(image, image_t::flag_horizontally_flipped, a != 0);
					set_image_modifier(image, image->modifier);
					if (image->flags & image_t::flag_uses_special_offset) update_image_special_offset(image);
				}
				break;
			case opc_playsnd:
				a = *p++;
				if (noop) break;
				play_sound(a, image->sprite->position);
				break;
			case opc_playsndrand:
				playsndrand();
				break;
			case opc_playsndbtwn:
				a = *p++;
				b = *p++;
				if (noop) break;
				play_sound(a + lcg_rand(5) % (b - a + 1), image->sprite->position);
				break;
			case opc_domissiledmg:
			case opc_dogrddamage:
				if (noop) break;
				if (iscript_bullet) bullet_hit(iscript_bullet);
				break;
			case opc_attackmelee:
				if (!noop && iscript_unit) melee_deal_damage(iscript_unit);
				playsndrand();
				break;

			case opc_followmaingraphic:
				if (noop) break;
				if (image_t* main_image = image->sprite->main_image) {
					auto frame_index = main_image->frame_index;
					bool flipped = i_flag(main_image, image_t::flag_horizontally_flipped);
					if (image->frame_index != frame_index  || i_flag(image, image_t::flag_horizontally_flipped) != flipped) {
						image->frame_index_base = main_image->frame_index_base;
						set_image_frame_index_offset(image, main_image->frame_index_offset, flipped);
					}
				}
				break;
			case opc_randcondjmp:
				a = *p++;
				b = *p++;
				if ((lcg_rand(7) & 0xff) <= a) {
					p = program_data + b;
				}
				break;

			case opc_turnccwise:
				a = *p++;
				if (noop) break;
				if (iscript_unit) set_unit_heading(iscript_unit, iscript_unit->heading - 8_dir * a);
				break;
			case opc_turncwise:
				a = *p++;
				if (noop) break;
				if (iscript_unit) set_unit_heading(iscript_unit, iscript_unit->heading + 8_dir * a);
				break;
			case opc_turn1cwise:
				if (noop) break;
				if (iscript_unit && !iscript_unit->order_target.unit) set_unit_heading(iscript_unit, iscript_unit->heading + 8_dir);
				break;
			case opc_turnrand:
				a = *p++;
				if (noop) break;
				if (lcg_rand(6) % 4 == 1) {
					if (iscript_unit) set_unit_heading(iscript_unit, iscript_unit->heading - 8_dir * a);
				} else {
					if (iscript_unit) set_unit_heading(iscript_unit, iscript_unit->heading + 8_dir * a);
				}
				break;

			case opc_sigorder:
				a = *p++;
				if (noop) break;
				if (iscript_flingy) iscript_flingy->order_signal |= a;
				break;
			case opc_attackwith:
				a = *p++;
				if (noop) break;
				if (iscript_unit) attack_with(a);
				break;
			case opc_attack:
				if (noop) break;
				if (iscript_unit && iscript_unit->order_target.unit) {
					if (!u_flying(iscript_unit->order_target.unit)) {
						attack_with(1);
					} else attack_with(2);
				}
				break;
			case opc_castspell:
				if (noop) break;
				if (iscript_unit && iscript_unit->order_type->weapon != WeaponTypes::None) {
					if (spell_order_valid(iscript_unit)) {
						attack_with_weapon(get_weapon_type(iscript_unit->order_type->weapon));
					}
				}
				break;
			case opc_useweapon:
				a = *p++;
				if (noop) break;
				if (iscript_unit) use_weapon(iscript_unit, (WeaponTypes)a);
				break;
			case opc_move:
				a = *p++;
				if (distance_moved) {
					if (iscript_unit) *distance_moved = get_modified_unit_speed(iscript_unit, fp8::integer(a));
				}
				if (noop) break;
				if (iscript_unit) set_next_speed(iscript_unit, get_modified_unit_speed(iscript_unit, fp8::integer(a)));
				break;
			case opc_gotorepeatattk:
				if (noop) break;
				if (iscript_unit) u_unset_movement_flag(iscript_unit, 8);
				break;
			case opc_engframe:
				a = *p++;
				if (noop) break;
				image->frame_index_base = a;
				set_image_frame_index_offset(image, image->sprite->main_image->frame_index_offset, i_flag(image->sprite->main_image, image_t::flag_horizontally_flipped));
				break;
			case opc_engset:
				a = *p++;
				if (noop) break;
				image->frame_index_base = image->sprite->main_image->frame_index_base + (image->sprite->main_image->grp->frames.size() & 0x7fff) * a;
				set_image_frame_index_offset(image, image->sprite->main_image->frame_index_offset, i_flag(image->sprite->main_image, image_t::flag_horizontally_flipped));
				break;

			case opc_nobrkcodestart:
				if (noop) break;
				if (iscript_unit) {
					u_set_status_flag(iscript_unit, unit_t::status_flag_iscript_nobrk);
					iscript_unit->sprite->flags |= sprite_t::flag_iscript_nobrk;
				}
				break;
			case opc_nobrkcodeend:
				if (noop) break;
				if (iscript_unit) {
					u_unset_status_flag(iscript_unit, unit_t::status_flag_iscript_nobrk);
					iscript_unit->sprite->flags &= ~sprite_t::flag_iscript_nobrk;
					if (!iscript_unit->order_queue.empty() && iscript_unit->user_action_flags & 1) {
						iscript_run_to_idle(iscript_unit);
						activate_next_order(iscript_unit);
					}
				}
				break;
			case opc_ignorerest:
				if (noop) break;
				if (iscript_unit && !iscript_unit->order_target.unit) {
					iscript_run_to_idle(iscript_unit);
					break;
				}
				state.wait = 10;
				state.program_counter = p - 1 - program_data;
				return true;
			case opc_attkshiftproj:
				a = *p++;
				if (noop) break;
				if (iscript_unit) attack_with_forward_offset(1, a);
				break;
			case opc_tmprmgraphicstart:
				if (noop) break;
				hide_image(image);
				break;
			case opc_tmprmgraphicend:
				if (noop) break;
				show_image(image);
				break;

			case opc_setfldirect:
				a = *p++;
				if (noop) break;
				if (iscript_unit) set_unit_heading(iscript_unit, 8_dir * a);
				break;

			case opc_setflspeed:
				a = *p++;
				if (noop) break;
				if (iscript_unit) iscript_unit->flingy_top_speed = fp8::from_raw(a);
				break;

			case opc_call:
				a = *p++;
				state.return_address = p - program_data;
				p = program_data + a;
				break;
			case opc_return:
				p = program_data + state.return_address;
				break;

			case opc_creategasoverlays:
				a = *p++;
				if (noop) break;
				if (iscript_unit && ut_resource(iscript_unit)) {
					ImageTypes image_id = iscript_unit->building.resource.resource_count ? ImageTypes::IMAGEID_Vespene_Geyser_Smoke1 : ImageTypes::IMAGEID_Vespene_Geyser_Smoke1_Overlay;
					image_id = (ImageTypes)((size_t)image_id + a);
					create_image(get_image_type(image_id), image->sprite, image->offset + get_image_lo_offset(image, 2, a), image_order_above, image);
				}
				break;
			case opc_pwrupcondjmp:
				a = *p++;
				if (image->sprite && image->sprite->main_image != image) {
					p = program_data + a;
				}
				break;
			case opc_trgtrangecondjmp:
				a = *p++;
				b = *p++;
				if (noop) continue;
				if (iscript_unit && iscript_unit->order_target.unit) {
					xy pos = get_bullet_appear_at_target_pos(iscript_unit, iscript_unit->order_target.unit);
					if (xy_length(to_xy_fp8(pos) - iscript_unit->exact_position).integer_part() <= a) {
						p = program_data + b;
					}
				}
				break;
			case opc_trgtarccondjmp:
				a = *p++;
				b = *p++;
				c = *p++;
				if (noop) break;
				if (iscript_unit && iscript_unit->order_target.unit) {
					if (fp8::extend(direction_t::from_raw(a) - xy_direction(iscript_unit->order_target.unit->sprite->position - iscript_unit->sprite->position)).abs() < fp8::from_raw(b)) {
						p = program_data + c;
					}
				}
				break;
			case opc_curdirectcondjmp:
				a = *p++;
				b = *p++;
				c = *p++;
				if (noop) break;
				if (iscript_unit && fp8::extend(iscript_unit->heading - direction_t::from_raw(a)).abs() < fp8::from_raw(b)) {
					p = program_data + c;
				}
				break;
			case opc_imgulnextid:
				a = *p++;
				b = *p++;
				if (noop) break;
				add_image((ImageTypes)((int)image->image_type->id + 1), image->offset + xy(a, b), image_order_below);
				break;

			case opc_liftoffcondjmp:
				a = *p++;
				if (noop) break;
				if (iscript_unit && u_flying(iscript_unit)) {
					p = program_data + a;
				}
				break;
			case opc_warpoverlay:
				a = *p++;
				if (noop) break;
				image->modifier_data1 = a & 0xff;
				image->modifier_data2 = (a >> 8) & 0xff;
				break;
			case opc_orderdone:
				a = *p++;
				if (noop) break;
				if (iscript_flingy) iscript_flingy->order_signal &= ~a;
				break;
			case opc_grdsprol:
				a = *p++;
				b = *p++;
				c = *p++;
				if (noop) break;
				if (unit_type_can_fit_at(get_unit_type(UnitTypes::Terran_Marine), image->sprite->position + image->offset + xy(b, c))) {
					create_thingy_at_image(image, get_sprite_type((SpriteTypes)a), xy(b, c), image->sprite->elevation_level + 1);
				}
				break;
			default:
				error("iscript: unhandled opcode %d", opc);
			}
		}

	}

bool state_functions::initialize_unit_type(unit_t* u, const unit_type_t* unit_type, xy pos, int owner) {

		auto ius = make_thingy_setter(iscript_unit, u);
		if (!initialize_flingy(u, unit_type->flingy, pos, owner, 0_dir)) return false;

		u->owner = owner;
		u->order_type = get_order_type(Orders::Fatal);
		u->order_state = 0;
		u->order_signal = 0;
		u->order_unit_type = nullptr;
		u->main_order_timer = 0;
		u->ground_weapon_cooldown = 0;
		u->air_weapon_cooldown = 0;
		u->spell_cooldown = 0;
		u->order_target = {};
		u->unit_type = unit_type;
		u->carrying_flags = 0;
		u->secondary_order_timer = 0;

		if (!iscript_execute_sprite(u->sprite)) {
			u->sprite = nullptr;
			return false;
		}
		u->last_attacking_player = 8;
		u->shield_points = fp8::integer(u->unit_type->shield_points);
		if (unit_is(u, UnitTypes::Protoss_Shield_Battery)) u->energy = fp8::integer(100);
		else u->energy = unit_max_energy(u) / 4;

		u->sprite->elevation_level = unit_type->elevation_level;
		u_set_status_flag(u, unit_t::status_flag_grounded_building, ut_building(u));
		u_set_status_flag(u, unit_t::status_flag_flying, ut_flyer(u));
		u_set_status_flag(u, unit_t::status_flag_can_turn, ut_can_turn(u));
		u_set_status_flag(u, unit_t::status_flag_can_move, ut_can_move(u));
		u_set_status_flag(u, unit_t::status_flag_ground_unit, !ut_flyer(u));
		if (u->unit_type->elevation_level < 12) u->pathing_flags |= 1;
		else u->pathing_flags &= ~1;
		u->building.addon = nullptr;
		u->building.addon_build_type = nullptr;
		u->building.upgrade_research_time = 0;
		u->building.researching_type = nullptr;
		u->building.upgrading_type = nullptr;
		u->building.larva_timer = 0;
		u->building.is_landing = false;
		u->building.creep_timer = 0;
		u->building.upgrading_level = 0;
		bool building_union_used = false;
		if (ut_resource(u)) {
			if (building_union_used) error("building union already used");
			building_union_used = true;
			u->building.resource.resource_count = 0;
			u->building.resource.resource_iscript = 0;
			u->building.resource.is_being_gathered = false;
			u->building.resource.gather_queue.clear();
		} else if (unit_is_mineral_field(unit_type)) error("mineral field is not a resource");
		if (unit_is(u, UnitTypes::Terran_Nuclear_Silo)) {
			if (building_union_used) error("building union already used");
			building_union_used = true;
			u->building.silo = {};
		}
		if (unit_is_hatchery(u)) {
			if (building_union_used) error("building union already used");
			building_union_used = true;
			u->building.hatchery.larva_spawn_side_values = {};
		}
		if (unit_is_nydus(u)) {
			if (building_union_used) error("building union already used");
			building_union_used = true;
			u->building.nydus.exit = nullptr;
		}
		if (unit_is(u, UnitTypes::Protoss_Pylon)) {
			if (building_union_used) error("building union already used");
			building_union_used = true;
			u->building.pylon.psionic_matrix_link = {nullptr, nullptr};
			u->building.pylon.psi_field_sprite = nullptr;
		}
		bool unit_union_used = false;
		if (unit_is_ghost(u)) {
			if (unit_union_used) error("unit union already used");
			unit_union_used = true;
			u->ghost.nuke_dot = nullptr;
		}
		if (unit_is_vulture(u)) {
			if (unit_union_used) error("unit union already used");
			unit_union_used = true;
			u->vulture.spider_mine_count = 0;
		}
		if (unit_is_carrier(u)) {
			if (unit_union_used) error("unit union already used");
			unit_union_used = true;
			u->carrier.inside_units.clear();
			u->carrier.outside_units.clear();
			u->carrier.inside_count = 0;
			u->carrier.outside_count = 0;
		}
		if (unit_is_reaver(u)) {
			if (unit_union_used) error("unit union already used");
			unit_union_used = true;
			u->reaver.inside_units.clear();
			u->reaver.outside_units.clear();
			u->reaver.inside_count = 0;
			u->reaver.outside_count = 0;
		}
		if (unit_is_fighter(u)) {
			if (unit_union_used) error("unit union already used");
			unit_union_used = true;
			u->fighter.parent = nullptr;
			u->fighter.fighter_link = {nullptr, nullptr};
			u->fighter.is_outside = false;
		}

		if (ut_worker(u)) {
			u->worker.powerup = nullptr;
			u->worker.target_resource_position = {};
			u->worker.target_resource_unit = nullptr;
			u->worker.repair_timer = 0;
			u->worker.is_gathering = false;
			u->worker.resources_carried = 0;
			u->worker.gather_target = nullptr;
		}

		u->path = nullptr;
		u->movement_state = movement_states::UM_Init;
		u->move_target_timer = 0;
		u_set_status_flag(u, unit_t::status_flag_invincible, ut_invincible(u));

		u->damage_overlay_state = damage_overlay_states(u);

		if (u->unit_type->build_time == 0) {
			u->remaining_build_time = 1;
			u->hp_construction_rate = 1_fp8;
		} else {
			u->remaining_build_time = u->unit_type->build_time;
			u->hp_construction_rate = (u->unit_type->hitpoints - u->unit_type->hitpoints / 10 + fp8::from_raw(u->unit_type->build_time) - 1_fp8) / u->unit_type->build_time;
			if (u->hp_construction_rate == 0_fp8) u->hp_construction_rate = 1_fp8;
		}
		if (u->unit_type->has_shield && u_grounded_building(u)) {
			fp8 max_shields = fp8::integer(u->unit_type->shield_points);
			u->shield_points = max_shields / 10;
			if (u->unit_type->build_time == 0) {
				u->shield_construction_rate = fp8::integer(1);
			} else {
				u->shield_construction_rate = (max_shields - u->shield_points) / u->unit_type->build_time;
				if (u->shield_construction_rate == 0_fp8) u->shield_construction_rate = fp8::integer(1);
			}
		}
		update_unit_speed_upgrades(u);
		update_unit_speed(u);

		return true;
	}

void state_functions::destroy_unit_impl(unit_t* u) {
		if (unit_is_carrier(u)) {
			kill_interceptors(u);
		} else if (unit_is_reaver(u)) {
			for (auto i = u->reaver.inside_units.begin(); i != u->reaver.inside_units.end();) {
				unit_t* n = &*i++;
				kill_unit(n);
			}
			for (auto i = u->reaver.outside_units.begin(); i != u->reaver.outside_units.end();) {
				unit_t* n = &*i++;
				n->fighter.parent = nullptr;
				u->reaver.outside_units.remove(*n);
				--u->reaver.outside_count;
				n->fighter.fighter_link = {nullptr, nullptr};
			}
		} else if (unit_is_ghost(u)) {
			if (u->ghost.nuke_dot) {
				sprite_run_anim(u->ghost.nuke_dot->sprite, iscript_anims::Death);
				u->ghost.nuke_dot = nullptr;
			}
		} else if (ut_resource(u)) {
			u->building.resource.is_being_gathered = false;
			while (!u->building.resource.gather_queue.empty()) {
				unit_t* gatherer = &u->building.resource.gather_queue.front();
				gatherer->worker.gather_target = nullptr;
				u->building.resource.gather_queue.pop_front();
			}
		} else {
			switch (u->unit_type->id) {
			case UnitTypes::Protoss_Interceptor:
			case UnitTypes::Protoss_Scarab:
				if (u_completed(u)) {
					unit_t* parent = u->fighter.parent;
					if (u->fighter.parent) {
						if (u->fighter.is_outside) {
							if (unit_is(parent, UnitTypes::Protoss_Carrier)) {
								parent->carrier.outside_units.remove(*u);
								--parent->carrier.outside_count;
							} else if (unit_is(parent, UnitTypes::Protoss_Reaver)) {
								parent->reaver.outside_units.remove(*u);
								--parent->reaver.outside_count;
							}
						} else {
							if (unit_is(parent, UnitTypes::Protoss_Carrier)) {
								parent->carrier.inside_units.remove(*u);
								--parent->carrier.inside_count;
							} else if (unit_is(parent, UnitTypes::Protoss_Reaver)) {
								parent->reaver.inside_units.remove(*u);
								--parent->reaver.inside_count;
							}
						}
					}
					u->fighter.parent = nullptr;
					u->fighter.fighter_link = {nullptr, nullptr};
				}
				break;
			case UnitTypes::Terran_Nuclear_Silo:
				if (u->building.silo.nuke) {
					kill_unit(u->building.silo.nuke);
					u->building.silo.nuke = nullptr;
				}
				break;
			case UnitTypes::Terran_Nuclear_Missile:
				if (u->connected_unit && unit_is(u->connected_unit, UnitTypes::Terran_Nuclear_Silo)) {
					u->connected_unit->building.silo = {};
					u->connected_unit = nullptr;
				}
				break;
			case UnitTypes::Protoss_Pylon:
				if (u->building.pylon.psionic_matrix_link.first) {
					st.psionic_matrix_units.remove(*u);
					u->building.pylon.psionic_matrix_link = {nullptr, nullptr};
				}
				st.update_psionic_matrix = true;
				if (u->building.pylon.psi_field_sprite) {
					destroy_sprite(u->building.pylon.psi_field_sprite);
					u->building.pylon.psi_field_sprite = nullptr;
				}
				break;
			case UnitTypes::Zerg_Nydus_Canal:
				if (u->building.nydus.exit) {
					unit_t* exit = u->building.nydus.exit;
					u->building.nydus.exit = nullptr;
					exit->building.nydus.exit = nullptr;
					kill_unit(exit);
				}
				break;
			default:
				break;
			}
		}
		if (u_loaded(u)) unit_unload_impl(u, true);
		for (unit_t* n : loaded_units(u)) {
			if (unit_is(u, UnitTypes::Terran_Bunker)) {
				if (!unit_unload(n)) kill_unit(n);
			} else kill_unit(n);
		}
		u->loaded_units = {};
		for (unit_t* n : ptr(st.visible_units)) {
			remove_target_references(n, u);
		}
		for (unit_t* n : ptr(st.hidden_units)) {
			remove_target_references(n, u);
		}
		for (bullet_t* n : ptr(st.active_bullets)) {
			remove_target_references(n, u);
		}
		if (ut_worker(u)) {
			if (u->worker.gather_target) {
				if (u->worker.is_gathering) {
					gather_queue_next(u, u->worker.gather_target);
				} else {
					u->worker.gather_target->building.resource.gather_queue.remove(*u);
					u->worker.gather_target = nullptr;
				}
			}
		}
		if (ut_turret(u)) {
			increment_unit_counts(u, -1);
			u->subunit = nullptr;
			st.player_units[u->owner].remove(*u);
			bw_insert_list(st.dead_units, *u);
		} else {
			auto tid = u->unit_type->id;
			if (tid == UnitTypes::Terran_Refinery || tid == UnitTypes::Zerg_Extractor || tid == UnitTypes::Protoss_Assimilator) {
				if (tid == UnitTypes::Zerg_Extractor) remove_extractor_creep(u, u->sprite->position, true);
				if (u_completed(u)) add_completed_unit(u, -1, false);
				u_unset_status_flag(u, unit_t::status_flag_completed);
				morph_unit(u, get_unit_type(UnitTypes::Resource_Vespene_Geyser));
				u->order_type = u->unit_type->human_ai_idle;
				u->order_target = {};
				u->order_state = 0;
				u->order_unit_type = nullptr;
				u->hp = u->unit_type->hitpoints;
				set_unit_owner(u, 11, false);
				set_sprite_owner(u, 11);
				u_set_status_flag(u, unit_t::status_flag_completed);
				add_completed_unit(u, 1, true);
			} else {
				stop_unit(u);
				if (!us_hidden(u)) {
					unit_finder_remove(u);
					if (u_grounded_building(u)) set_unit_tiles_unoccupied(u, u->sprite->position);
					if (u_flying(u)) decrement_repulse_field(u);
				}
				if (!ut_building(u)) {
					if (u->cloak_counter) u->cloak_counter = 0;
					if (u->cloaked_unit_link.first) {
						st.cloaked_units.remove(*u);
						u->cloaked_unit_link = {nullptr, nullptr};
					}
					if (u_passively_cloaked(u)) u_unset_status_flag(u, unit_t::status_flag_passively_cloaked);
					if (u_requires_detector(u)) {
						// todo: callback for sound
					}
				}
				if (u_grounded_building(u)) {
					if (u->secondary_order_type->id == Orders::BuildAddon) {
						if (u->current_build_unit && !u_completed(u->current_build_unit)) {
							cancel_building_unit(u->current_build_unit);
						}
					}
					if (u->building.addon) building_abandon_addon(u);
					if (u->building.researching_type) cancel_research(u, true);
					if (u->building.upgrading_type) cancel_upgrade(u, true);
					if (unit_race(u) == race_t::zerg) {
						if (unit_is_morphing_building(u)) u_set_status_flag(u, unit_t::status_flag_completed);
						if (!remove_creep_provider(u)) u_set_status_flag(u, unit_t::status_flag_4000);
					}
					if (!u->build_queue.empty()) cancel_build_queue(u);
				}
				if (ut_flying_building(u) && u->building.is_landing) {
					set_unit_tiles_unoccupied(u, u->order_target.pos);
				}
				if (u->path) {
					free_path(u->path);
					u->path = nullptr;
				}
				if (u->current_build_unit) {
					if (u->secondary_order_type->id == Orders::Train || u->secondary_order_type->id == Orders::TrainFighter) {
						kill_unit(u->current_build_unit);
					}
				}
				set_secondary_order(u, get_order_type(Orders::Nothing));
				drop_carried_items(u);
				on_unit_deselect(u);
				on_unit_destroy(u);
				increment_unit_counts(u, -1);
				if (u_completed(u)) add_completed_unit(u, -1, false);
				st.player_units[u->owner].remove(*u);
				if (unit_is_map_revealer(u)) st.map_revealer_units.remove(*u);
				else if (us_hidden(u)) st.hidden_units.remove(*u);
				else st.visible_units.remove(*u);
				bw_insert_list(st.dead_units, *u);
			}
		}
	}

bool state_functions::initialize_unit(unit_t* u, const unit_type_t* unit_type, xy pos, int owner) {

		u->order_queue.clear();

		u->auto_target_unit = nullptr;
		u->connected_unit = nullptr;

		u->order_queue_count = 0;
		u->order_process_timer = 0;
		u->unknown_0x086 = 0;
		u->attack_notify_timer = 0;
		u->previous_unit_type = nullptr;
		u->last_event_timer = 0;
		u->last_event_color = 0;
		u->rank_increase = 0;
		u->kill_count = 0;

		u->remove_timer = 0;
		u->defensive_matrix_hp = 0_fp8;
		u->defensive_matrix_timer = 0;
		u->stim_timer = 0;
		u->ensnare_timer = 0;
		u->lockdown_timer = 0;
		u->irradiate_timer = 0;
		u->stasis_timer = 0;
		u->plague_timer = 0;
		u->storm_timer = 0;
		u->irradiated_by = nullptr;
		u->irradiate_owner = 0;
		u->parasite_flags = 0;
		u->cycle_counter = 0;
		u->blinded_by = 0;
		u->maelstrom_timer = 0;
		u->acid_spore_count = 0;
		u->acid_spore_time = {};
		u->status_flags = 0;
		u->user_action_flags = 0;
		u->pathing_flags = 0;
		u->previous_hp = 1;

		u->building.rally = {};

		if (!initialize_unit_type(u, unit_type, pos, owner)) return false;

		new (&u->build_queue) static_vector<const unit_type_t*, 5>();
		new (&u->build_queue_limbo) static_vector<const unit_type_t*, 5>();
		++u->unit_id_generation;
		u->wireframe_randomizer = lcg_rand(15) & 0xff;
		if (ut_turret(u)) u->hp = 1_fp8;
		else u->hp = u->unit_type->hitpoints / 10;
		if (u_grounded_building(u)) u->order_type = u->unit_type->human_ai_idle;
		else u->order_type = get_order_type(Orders::Nothing);
		set_secondary_order(u, get_order_type(Orders::Nothing));
		u->unit_finder_bounding_box = { {-1, -1}, {-1, -1} };
		st.player_units[owner].push_front(*u);
		increment_unit_counts(u, 1);

		if (u_grounded_building(u)) {
			unit_finder_insert(u);
			set_unit_tiles_occupied(u, u->sprite->position);
			check_unit_collision(u);
			if (u_flying(u)) increment_repulse_field(u);
			set_construction_graphic(u, true);
			set_sprite_visibility(u->sprite, 0);
		} else {
			u->sprite->flags |= sprite_t::flag_hidden;
			set_sprite_visibility(u->sprite, 0);
		}
		u->detected_flags = 0xffffffff;
		if (ut_turret(u)) {
			u->sprite->flags |= sprite_t::flag_turret;
		} else {
			if (!us_hidden(u)) {
				refresh_unit_vision(u);
			}
		}

		if (unit_is_vulture(u)) {
			u->vulture.spider_mine_count = 3;
		}

		return true;
	}

std::pair<bool, xy> state_functions::find_unit_placement(const unit_t* u, xy pos, rect bounds, bool terrain_displaces_unit) const {
		if (bounds.from.x < 0) bounds.from.x = 0;
		if (bounds.from.y < 0) bounds.from.y = 0;
		if (bounds.to.x >= (int)game_st.map_width) bounds.to.x = (int)game_st.map_width - 1;
		if (bounds.to.y >= (int)game_st.map_height - 32) bounds.to.y = (int)game_st.map_height - 32 - 1;
		auto blocking_unit_pred = [&](const unit_t* target) {
			if (unit_dead(target)) return false;
			if (u_no_collide(u) || u_no_collide(target)) return false;
			if (ut_powerup(u)) {
				return u_grounded_building(target) || ut_powerup(target);
			}
			if (unit_is(target, UnitTypes::Terran_Starport)) {
				if (unit_is(u, UnitTypes::Terran_Wraith)) return true;
				if (unit_is(u, UnitTypes::Terran_Dropship)) return true;
				if (unit_is(u, UnitTypes::Terran_Science_Vessel)) return true;
				if (unit_is(u, UnitTypes::Terran_Battlecruiser)) return true;
				if (unit_is(u, UnitTypes::Terran_Valkyrie)) return true;
			}
			if (unit_is(target, UnitTypes::Protoss_Robotics_Facility)) {
				if (unit_is(u, UnitTypes::Protoss_Shuttle)) return true;
				if (unit_is(u, UnitTypes::Protoss_Observer)) return true;
			}
			if (unit_is(target, UnitTypes::Protoss_Stargate)) {
				if (unit_is(u, UnitTypes::Protoss_Scout)) return true;
				if (unit_is(u, UnitTypes::Protoss_Carrier)) return true;
				if (unit_is(u, UnitTypes::Protoss_Arbiter)) return true;
				if (unit_is(u, UnitTypes::Protoss_Corsair)) return true;
			}
			return u_flying(u) == u_flying(target);
		};
		const unit_t* blocking_unit = find_unit(unit_inner_bounding_box(u, pos), blocking_unit_pred);
		if (!blocking_unit && is_in_bounds(unit_inner_bounding_box(u, pos), {{0, 0}, {(int)game_st.map_width, (int)game_st.map_height - 32}})) {
			if (u_flying(u) || unit_type_can_fit_at(u->unit_type, pos)) return {true, pos};
			if (!terrain_displaces_unit) {
				st.last_error = 60;
				return {false, {}};
			}
		}

		xy find_result;

		auto find = [&](xy pos, int width, int height) {
			rect bb;
			bb.from.x = pos.x / 8u * 8u;
			bb.from.y = pos.y / 8u * 8u;
			bb.to.x = (pos.x + width + 7) / 8u * 8u;
			bb.to.y = (pos.y + height + 7) / 8u * 8u;
			if (bb.from.x < bounds.from.x) bb.from.x = bounds.from.x;
			if (bb.from.y < bounds.from.y) bb.from.y = bounds.from.y;
			if (bb.to.x > bounds.to.x) bb.to.x = bounds.to.x;
			if (bb.to.y > bounds.to.y) bb.to.y = bounds.to.y;

			if (width > (u->unit_type->dimensions.from.x + u->unit_type->dimensions.to.x + 1) * 2) {
				bb.from.x += (u->unit_type->dimensions.from.x + u->unit_type->dimensions.to.x + 1 + 7) / 8u * 8u;
			}

			rect search_bb = unit_inner_bounding_box(u, {bb.from.x, bb.to.y});

			for (int x = bb.from.x; x <= bb.to.x;) {
				if (is_inner_bb_move_target_in_valid_bounds(search_bb)) {
					const unit_t* n = find_unit(search_bb, blocking_unit_pred);
					if (n) {
						int inc = n->sprite->position.x + n->unit_type->dimensions.to.x + 1 - search_bb.from.x;
						inc += (8 - ((x + inc) & 7)) & 7;
						search_bb.from.x += inc;
						search_bb.to.x += inc;
						x += inc;
						continue;
					} else {
						xy pos{x, bb.to.y};
						if (is_reachable(u, pos)) {
							if (u_flying(u) || unit_type_can_fit_at(u->unit_type, pos)) {
								find_result = pos;
								return true;
							}
						}
					}
				}
				search_bb.from.x += 8;
				search_bb.to.x += 8;
				x += 8;
			}

			search_bb = unit_inner_bounding_box(u, {bb.to.x, bb.to.y});

			for (int y = bb.to.y; y >= bb.from.y;) {
				if (is_inner_bb_move_target_in_valid_bounds(search_bb)) {
					const unit_t* n = find_unit(search_bb, blocking_unit_pred);
					if (n) {
						int dec = search_bb.to.y - (n->sprite->position.y - n->unit_type->dimensions.from.y - 1);
						dec += (8 - ((y - dec) & 7)) & 7;
						search_bb.from.y -= dec;
						search_bb.to.y -= dec;
						y -= dec;
						continue;
					} else {
						xy pos{bb.to.x, y};
						if (is_reachable(u, pos)) {
							if (u_flying(u) || unit_type_can_fit_at(u->unit_type, pos)) {
								find_result = pos;
								return true;
							}
						}
					}
				}
				search_bb.from.y -= 8;
				search_bb.to.y -= 8;
				y -= 8;
			}

			if (width > (u->unit_type->dimensions.from.x + u->unit_type->dimensions.to.x + 1) * 2) {
				bb.from.x -= (u->unit_type->dimensions.from.x + u->unit_type->dimensions.to.x + 1 + 7) / 8u * 8u;
			}

			search_bb = unit_inner_bounding_box(u, {bb.to.x, bb.from.y});

			for (int x = bb.to.x; x >= bb.from.x;) {
				if (is_inner_bb_move_target_in_valid_bounds(search_bb)) {
					const unit_t* n = find_unit(search_bb, blocking_unit_pred);
					if (n) {
						int dec = search_bb.to.x - (n->sprite->position.x - n->unit_type->dimensions.from.x - 1);
						dec += (8 - ((x - dec) & 7)) & 7;
						search_bb.from.x -= dec;
						search_bb.to.x -= dec;
						x -= dec;
						continue;
					} else {
						xy pos{x, bb.from.y};
						if (is_reachable(u, pos)) {
							if (u_flying(u) || unit_type_can_fit_at(u->unit_type, pos)) {
								find_result = pos;
								return true;
							}
						}
					}
				}
				search_bb.from.x -= 8;
				search_bb.to.x -= 8;
				x -= 8;
			}

			search_bb = unit_inner_bounding_box(u, {bb.from.x, bb.from.y});

			for (int y = bb.from.y; y <= bb.to.y;) {
				if (is_inner_bb_move_target_in_valid_bounds(search_bb)) {
					const unit_t* n = find_unit(search_bb, blocking_unit_pred);
					if (n) {
						int inc = n->sprite->position.y + n->unit_type->dimensions.to.y + 1 - search_bb.from.y;
						inc += (8 - ((y + inc) & 7)) & 7;
						search_bb.from.y += inc;
						search_bb.to.y += inc;
						y += inc;
						continue;
					} else {
						xy pos{bb.from.x, y};
						if (is_reachable(u, pos)) {
							if (u_flying(u) || unit_type_can_fit_at(u->unit_type, pos)) {
								find_result = pos;
								return true;
							}
						}
					}
				}
				search_bb.from.y += 8;
				search_bb.to.y += 8;
				y += 8;
			}

			return false;
		};


		int width = 8;
		int height = 8;
		if (blocking_unit) {
			int new_width = u->unit_type->dimensions.from.x + blocking_unit->unit_type->dimensions.to.x + 2;
			int new_height = u->unit_type->dimensions.from.y + blocking_unit->unit_type->dimensions.to.y + 2;
			if (new_width > width) width = new_width;
			if (new_height > height) height = new_height;
		}
		while (true) {
			xy npos = pos - xy(width, height);
			if (npos.x < bounds.from.x && npos.y < bounds.from.y && pos.x + width > bounds.to.x && pos.y + height > bounds.to.y)  break;
			if (find(npos, width * 2, height * 2)) return {true, find_result};
			width += 16;
			height += 16;
		}
		st.last_error = 60;
		return {false, {}};
	}

bool state_functions::unit_can_build(const unit_t* u, const unit_type_t* unit_type) const {
		if (!u_completed(u)) return false;
		if (unit_is_disabled(u)) return false;
		if (u_hallucination(u)) return false;
		int owner = u->owner;
		if (!game_st.unit_type_allowed[owner][unit_type->id]) return false;
		if (u->build_queue.size() >= 5) {
			if (u->build_queue.back()->id <= UnitTypes::Spell_Disruption_Web) return false;
		}

		switch (unit_type->id) {
		case UnitTypes::Terran_Marine:
			if (!unit_is(u, UnitTypes::Terran_Barracks)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case UnitTypes::Terran_Ghost:
			if (!unit_is(u, UnitTypes::Terran_Barracks)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Covert_Ops)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Academy)) return false;
			return true;
		case UnitTypes::Terran_Vulture:
			if (!unit_is(u, UnitTypes::Terran_Factory)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			return true;
		case UnitTypes::Terran_Goliath:
			if (!unit_is(u, UnitTypes::Terran_Factory)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Armory)) return false;
			return true;
		case UnitTypes::Terran_Siege_Tank_Tank_Mode:
			if (!unit_is(u, UnitTypes::Terran_Factory)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!unit_has_addon(u, UnitTypes::Terran_Machine_Shop)) return false;
			return true;
		case UnitTypes::Terran_SCV:
			if (!unit_is(u, UnitTypes::Terran_Command_Center)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case UnitTypes::Terran_Wraith:
			if (!unit_is(u, UnitTypes::Terran_Starport)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case UnitTypes::Terran_Science_Vessel:
			if (!unit_is(u, UnitTypes::Terran_Starport)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			if (!unit_has_addon(u, UnitTypes::Terran_Control_Tower)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Science_Facility)) return false;
			return true;
		case UnitTypes::Terran_Dropship:
			if (!unit_is(u, UnitTypes::Terran_Starport)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			if (!unit_has_addon(u, UnitTypes::Terran_Control_Tower)) return false;
			return true;
		case UnitTypes::Terran_Battlecruiser:
			if (!unit_is(u, UnitTypes::Terran_Starport)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			if (!unit_has_addon(u, UnitTypes::Terran_Control_Tower)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Physics_Lab)) return false;
			return true;
		case UnitTypes::Terran_Firebat:
			if (!unit_is(u, UnitTypes::Terran_Barracks)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Academy)) return false;
			return true;
		case UnitTypes::Terran_Nuclear_Missile:
			if (!unit_is(u, UnitTypes::Terran_Nuclear_Silo)) return false;
			if (ut_building(u) && u->building.silo.nuke) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UnitTypes::Terran_Medic:
			if (!unit_is(u, UnitTypes::Terran_Barracks)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Academy)) return false;
			return true;
		case UnitTypes::Terran_Valkyrie:
			if (!unit_is(u, UnitTypes::Terran_Starport)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			if (!u_grounded_building(u)) return false;
			if (!unit_has_addon(u, UnitTypes::Terran_Control_Tower)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Armory)) return false;
			return true;
		case UnitTypes::Zerg_Zergling:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Spawning_Pool)) return false;
			return true;
		case UnitTypes::Zerg_Hydralisk:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hydralisk_Den)) return false;
			return true;
		case UnitTypes::Zerg_Ultralisk:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Ultralisk_Cavern)) return false;
			return true;
		case UnitTypes::Zerg_Drone:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			return true;
		case UnitTypes::Zerg_Overlord:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			return true;
		case UnitTypes::Zerg_Mutalisk:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Spire) && !player_has_unit(owner, UnitTypes::Zerg_Greater_Spire)) return false;
			return true;
		case UnitTypes::Zerg_Guardian:
			if (!unit_is(u, UnitTypes::Zerg_Mutalisk)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Greater_Spire)) return false;
			return true;
		case UnitTypes::Zerg_Queen:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Queens_Nest)) return false;
			return true;
		case UnitTypes::Zerg_Defiler:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Defiler_Mound)) return false;
			return true;
		case UnitTypes::Zerg_Scourge:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Spire) && !player_has_unit(owner, UnitTypes::Zerg_Greater_Spire)) return false;
			return true;
		case UnitTypes::Zerg_Infested_Terran:
			if (!unit_is(u, UnitTypes::Zerg_Infested_Command_Center)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case UnitTypes::Zerg_Devourer:
			if (!unit_is(u, UnitTypes::Zerg_Mutalisk)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Greater_Spire)) return false;
			return true;
		case UnitTypes::Zerg_Lurker:
			if (!unit_is(u, UnitTypes::Zerg_Hydralisk)) return false;
			if (!player_has_researched(owner, TechTypes::Lurker_Aspect)) return false;
			return true;
		case UnitTypes::Protoss_Probe:
			if (!unit_is(u, UnitTypes::Protoss_Nexus)) return false;
			if (unit_is_building_addon(u) || unit_is_building_protoss_thing(u)) return false;
			return true;
		case UnitTypes::Protoss_Zealot:
			if (!unit_is(u, UnitTypes::Protoss_Gateway)) return false;
			return true;
		case UnitTypes::Protoss_Dragoon:
			if (!unit_is(u, UnitTypes::Protoss_Gateway)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Cybernetics_Core)) return false;
			return true;
		case UnitTypes::Protoss_High_Templar:
			if (!unit_is(u, UnitTypes::Protoss_Gateway)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Templar_Archives)) return false;
			return true;
		case UnitTypes::Protoss_Shuttle:
			if (!unit_is(u, UnitTypes::Protoss_Robotics_Facility)) return false;
			return true;
		case UnitTypes::Protoss_Scout:
			if (!unit_is(u, UnitTypes::Protoss_Stargate)) return false;
			return true;
		case UnitTypes::Protoss_Arbiter:
			if (!unit_is(u, UnitTypes::Protoss_Stargate)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Arbiter_Tribunal)) return false;
			return true;
		case UnitTypes::Protoss_Carrier:
			if (!unit_is(u, UnitTypes::Protoss_Stargate)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Fleet_Beacon)) return false;
			return true;
		case UnitTypes::Protoss_Interceptor:
			if (!unit_is_carrier(u)) return false;
			if (unit_interceptor_count(u) + unit_queued_fighter_units(u) >= unit_max_interceptor_count(u)) return false;
			return true;
		case UnitTypes::Protoss_Reaver:
			if (!unit_is(u, UnitTypes::Protoss_Robotics_Facility)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Robotics_Support_Bay)) return false;
			return true;
		case UnitTypes::Protoss_Scarab:
			if (!unit_is_reaver(u)) return false;
			if (unit_scarab_count(u) + unit_queued_fighter_units(u) >= unit_max_scarab_count(u)) return false;
			return true;
		case UnitTypes::Protoss_Observer:
			if (!unit_is(u, UnitTypes::Protoss_Robotics_Facility)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Observatory)) return false;
			return true;
		case UnitTypes::Protoss_Corsair:
			if (!unit_is(u, UnitTypes::Protoss_Stargate)) return false;
			return true;
		case UnitTypes::Protoss_Dark_Templar:
			if (!unit_is(u, UnitTypes::Protoss_Gateway)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Templar_Archives)) return false;
			return true;
		case UnitTypes::Terran_Command_Center:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			return true;
		case UnitTypes::Terran_Comsat_Station:
			if (!unit_is(u, UnitTypes::Terran_Command_Center)) return false;
			if (unit_addon(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Academy)) return false;
			return true;
		case UnitTypes::Terran_Nuclear_Silo:
			if (!unit_is(u, UnitTypes::Terran_Command_Center)) return false;
			if (unit_addon(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Covert_Ops)) return false;
			return true;
		case UnitTypes::Terran_Supply_Depot:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			return true;
		case UnitTypes::Terran_Refinery:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			return true;
		case UnitTypes::Terran_Barracks:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Command_Center)) return false;
			return true;
		case UnitTypes::Terran_Academy:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Barracks)) return false;
			return true;
		case UnitTypes::Terran_Factory:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Barracks)) return false;
			return true;
		case UnitTypes::Terran_Starport:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Factory)) return false;
			return true;
		case UnitTypes::Terran_Control_Tower:
			if (!unit_is(u, UnitTypes::Terran_Starport)) return false;
			if (unit_addon(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UnitTypes::Terran_Science_Facility:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Starport)) return false;
			return true;
		case UnitTypes::Terran_Covert_Ops:
			if (!unit_is(u, UnitTypes::Terran_Science_Facility)) return false;
			if (unit_addon(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UnitTypes::Terran_Physics_Lab:
			if (!unit_is(u, UnitTypes::Terran_Science_Facility)) return false;
			if (unit_addon(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UnitTypes::Terran_Machine_Shop:
			if (!unit_is(u, UnitTypes::Terran_Factory)) return false;
			if (unit_addon(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UnitTypes::Terran_Engineering_Bay:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Command_Center)) return false;
			return true;
		case UnitTypes::Terran_Armory:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Factory)) return false;
			return true;
		case UnitTypes::Terran_Missile_Turret:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Engineering_Bay)) return false;
			return true;
		case UnitTypes::Terran_Bunker:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (unit_is(u, UnitTypes::Terran_SCV) && u->order_type->id == Orders::ConstructingBuilding) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Barracks)) return false;
			return true;
		case UnitTypes::Zerg_Hatchery:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			return true;
		case UnitTypes::Zerg_Lair:
			if (!unit_is(u, UnitTypes::Zerg_Hatchery)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Spawning_Pool)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UnitTypes::Zerg_Hive:
			if (!unit_is(u, UnitTypes::Zerg_Lair)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Queens_Nest)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UnitTypes::Zerg_Spawning_Pool:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hatchery) && !player_has_unit(owner, UnitTypes::Zerg_Lair) && !player_has_unit(owner, UnitTypes::Zerg_Hive)) return false;
			return true;
		case UnitTypes::Zerg_Hydralisk_Den:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Spawning_Pool)) return false;
			return true;
		case UnitTypes::Zerg_Defiler_Mound:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
			return true;
		case UnitTypes::Zerg_Greater_Spire:
			if (!unit_is(u, UnitTypes::Zerg_Spire)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
			return true;
		case UnitTypes::Zerg_Queens_Nest:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Lair) && !player_has_unit(owner, UnitTypes::Zerg_Hive)) return false;
			return true;
		case UnitTypes::Zerg_Evolution_Chamber:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hatchery) && !player_has_unit(owner, UnitTypes::Zerg_Lair) && !player_has_unit(owner, UnitTypes::Zerg_Hive)) return false;
			return true;
		case UnitTypes::Zerg_Ultralisk_Cavern:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
			return true;
		case UnitTypes::Zerg_Spire:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Lair) && !player_has_unit(owner, UnitTypes::Zerg_Hive)) return false;
			return true;
		case UnitTypes::Zerg_Nydus_Canal:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
			return true;
		case UnitTypes::Zerg_Creep_Colony:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_burrowed(u)) return false;
			return true;
		case UnitTypes::Zerg_Spore_Colony:
			if (!unit_is(u, UnitTypes::Zerg_Creep_Colony)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Evolution_Chamber)) return false;
			return true;
		case UnitTypes::Zerg_Sunken_Colony:
			if (!unit_is(u, UnitTypes::Zerg_Creep_Colony)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Spawning_Pool)) return false;
			return true;
		case UnitTypes::Zerg_Extractor:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			return true;
		case UnitTypes::Protoss_Nexus:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			return true;
		case UnitTypes::Protoss_Robotics_Facility:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Cybernetics_Core)) return false;
			return true;
		case UnitTypes::Protoss_Pylon:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			return true;
		case UnitTypes::Protoss_Assimilator:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			return true;
		case UnitTypes::Protoss_Observatory:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Robotics_Facility)) return false;
			return true;
		case UnitTypes::Protoss_Gateway:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Nexus)) return false;
			return true;
		case UnitTypes::Protoss_Photon_Cannon:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Forge)) return false;
			return true;
		case UnitTypes::Protoss_Citadel_of_Adun:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Cybernetics_Core)) return false;
			return true;
		case UnitTypes::Protoss_Cybernetics_Core:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Gateway)) return false;
			return true;
		case UnitTypes::Protoss_Templar_Archives:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Citadel_of_Adun)) return false;
			return true;
		case UnitTypes::Protoss_Forge:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Nexus)) return false;
			return true;
		case UnitTypes::Protoss_Stargate:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Cybernetics_Core)) return false;
			return true;
		case UnitTypes::Protoss_Fleet_Beacon:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Stargate)) return false;
			return true;
		case UnitTypes::Protoss_Arbiter_Tribunal:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Stargate)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Templar_Archives)) return false;
			return true;
		case UnitTypes::Protoss_Robotics_Support_Bay:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Robotics_Facility)) return false;
			return true;
		case UnitTypes::Protoss_Shield_Battery:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Protoss_Gateway)) return false;
			return true;
		default:
			return false;
		}
	}

bool state_functions::unit_order_allowed(const unit_t* u, const order_type_t* order) const {
		switch (order->id) {
		case Orders::Die:
			return true;
		case Orders::Stop:
			return true;
		case Orders::Guard:
			if (u_grounded_building(u)) return false;
			return true;
		case Orders::PlayerGuard:
			if (u_grounded_building(u)) return false;
			return true;
		case Orders::TurretGuard:
			if (!ut_turret(u)) return false;
			return true;
		case Orders::BunkerGuard:
			if (!unit_is(u, UnitTypes::Terran_Bunker)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::Move:
			if (!unit_can_move(u)) return false;
			return true;
		case Orders::InterceptorAttack:
			if (!unit_is(u, UnitTypes::Protoss_Interceptor)) return false;
			return true;
		case Orders::ScarabAttack:
			if (!unit_is(u, UnitTypes::Protoss_Scarab)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::SpiderMine:
			if (!unit_is(u, UnitTypes::Terran_Vulture_Spider_Mine)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::Carrier:
			if (!unit_is_carrier(u)) return false;
			return true;
		case Orders::Reaver:
			if (!unit_is_reaver(u)) return false;
			return true;
		case Orders::ReaverCarrierMove:
			if (!unit_is_carrier(u) && !unit_is_reaver(u)) return false;
			return true;
		case Orders::CarrierStop:
			if (!unit_is_carrier(u)) return false;
			return true;
		case Orders::ReaverStop:
			if (!unit_is_reaver(u)) return false;
			return true;
		case Orders::CarrierHoldPosition:
			if (!unit_is_carrier(u)) return false;
			return true;
		case Orders::ReaverHoldPosition:
			if (!unit_is_reaver(u)) return false;
			return true;
		case Orders::CarrierAttack:
			if (!unit_is_carrier(u)) return false;
			return true;
		case Orders::ReaverAttack:
			if (!unit_is_reaver(u)) return false;
			return true;
		case Orders::CarrierMoveToAttack:
			if (!unit_is_carrier(u)) return false;
			return true;
		case Orders::ReaverMoveToAttack:
			if (!unit_is_reaver(u)) return false;
			return true;
		case Orders::CarrierIgnore2:
			if (!unit_is_carrier(u) && !unit_is_reaver(u)) return false;
			return true;
		case Orders::CarrierFight:
			if (!unit_is_carrier(u)) return false;
			return true;
		case Orders::ReaverFight:
			if (!unit_is_reaver(u)) return false;
			return true;
		case Orders::AttackDefault:
			if (u_grounded_building(u)) return false;
			return true;
		case Orders::MoveToAttack:
			if (u_grounded_building(u)) return false;
			return true;
		case Orders::AttackUnit:
			if (!unit_can_move(u)) return false;
			return true;
		case Orders::AttackFixedRange:
			if (u_grounded_building(u)) return false;
			return true;
		case Orders::AttackTile:
			if (u_grounded_building(u)) return false;
			return true;
		case Orders::Hover:
			if (!unit_can_move(u)) return false;
			return true;
		case Orders::AttackMove:
			if (!unit_can_move(u)) return false;
			return true;
		case Orders::AtkMoveEP:
			if (!unit_can_move(u)) return false;
			return true;
		case Orders::StayInRange:
			if (!unit_can_move(u)) return false;
			return true;
		case Orders::TowerGuard:
			if (!unit_is(u, UnitTypes::Terran_Missile_Turret) && !unit_is(u, UnitTypes::Zerg_Spore_Colony) && !unit_is(u, UnitTypes::Zerg_Sunken_Colony) && !unit_is(u, UnitTypes::Protoss_Photon_Cannon)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::TowerAttack:
			if (!unit_is(u, UnitTypes::Terran_Missile_Turret) && !unit_is(u, UnitTypes::Zerg_Spore_Colony) && !unit_is(u, UnitTypes::Zerg_Sunken_Colony) && !unit_is(u, UnitTypes::Protoss_Photon_Cannon) && !unit_is_trap(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::TurretAttack:
			if (!ut_turret(u)) return false;
			return true;
		case Orders::Nothing:
			return true;
		case Orders::DroneStartBuild:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::DroneBuild:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::DroneLand:
			if (!unit_is(u, UnitTypes::Zerg_Drone)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::PlaceBuilding:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::PlaceProtossBuilding:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::CreateProtossBuilding:
			if (!unit_is(u, UnitTypes::Protoss_Probe)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::PlaceAddon:
			if (u_hallucination(u)) return false;
			return true;
		case Orders::RallyPointUnit:
			if (!u_grounded_building(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::RallyPointTile:
			if (!u_grounded_building(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::InfestedCommandCenter:
			if (!unit_is(u, UnitTypes::Terran_Command_Center)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::BuildNydusExit:
			if (!unit_is_nydus(u)) return false;
			if (u->building.nydus.exit) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::QueenHoldPosition:
			if (!unit_is_queen(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::CastInfestation:
			if (!unit_is_queen(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::MoveToInfest:
			if (!unit_is_queen(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::InfestingCommandCenter:
			if (!unit_is_queen(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::ConstructingBuilding:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::Repair:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::MoveToRepair:
			if (!unit_is(u, UnitTypes::Terran_SCV)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::ZergBirth:
			if (!unit_is(u, UnitTypes::Zerg_Egg) && !unit_is(u, UnitTypes::Zerg_Cocoon)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::Follow:
			if (!unit_can_move(u)) return false;
			return true;
		case Orders::InterceptorReturn:
			if (!ut_worker(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::BuildingLand:
			if (!ut_flying_building(u)) return false;
			if (u_grounded_building(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::BuildingLiftoff:
			if (!ut_flying_building(u)) return false;
			if (!u_grounded_building(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::LiftingOff:
			if (!ut_flying_building(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::CTFCOP2:
			if (!unit_is(u, UnitTypes::Special_Zerg_Flag_Beacon) && !unit_is(u, UnitTypes::Special_Terran_Flag_Beacon) && !unit_is(u, UnitTypes::Special_Protoss_Flag_Beacon)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::Larva:
			if (!unit_is(u, UnitTypes::Zerg_Larva)) return false;
			return true;
		case Orders::SpawningLarva:
			if (unit_is_hatchery(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::Harvest1:
			if (!ut_worker(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::Harvest2:
			if (!ut_worker(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::MoveToGas:
			if (!ut_worker(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::WaitForGas:
			if (!ut_worker(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::ReturnGas:
			if (!ut_worker(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::MoveToMinerals:
			if (!ut_worker(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::WaitForMinerals:
			if (!ut_worker(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::ReturnMinerals:
			if (!ut_worker(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::EnterTransport:
			return true;
		case Orders::Unload:
			if (!unit_provides_space(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::MoveUnload:
			if (!unit_provides_space(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::PickupTransport:
			if (!unit_provides_space(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::PickupBunker:
			if (!unit_is(u, UnitTypes::Terran_Bunker)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::PickupIdle:
			if (!unit_provides_space(u) && !unit_is(u, UnitTypes::Zerg_Overlord)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::PowerupIdle:
			if (!ut_powerup(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::WatchTarget:
			return true;
		case Orders::InitCreepGrowth:
			if (!unit_is(u, UnitTypes::Zerg_Creep_Colony) && !unit_is(u, UnitTypes::Zerg_Hatchery) && !unit_is(u, UnitTypes::Zerg_Lair) && !unit_is(u, UnitTypes::Zerg_Hive)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::StoppingCreepGrowth:
			if (!unit_is(u, UnitTypes::Zerg_Spore_Colony) && !unit_is(u, UnitTypes::Zerg_Sunken_Colony)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::SpreadCreep:
			if (u_hallucination(u)) return false;
			return true;
		case Orders::GuardianAspect:
			if (!unit_is(u, UnitTypes::Zerg_Mutalisk)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::HoldPosition:
			if (!unit_can_hold_position(u)) return false;
			return true;
		case Orders::Patrol:
			if (!unit_can_move(u)) return false;
			return true;
		case Orders::RechargeShieldsBattery:
			if (!unit_is(u, UnitTypes::Protoss_Shield_Battery)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::Scanner:
			if (!unit_is(u, UnitTypes::Spell_Scanner_Sweep)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::NukeWait:
			if (!unit_is(u, UnitTypes::Terran_Nuclear_Missile)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::NukeLaunch:
			if (!unit_is(u, UnitTypes::Terran_Nuclear_Missile)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::NukePaint:
			if (!unit_is(u, UnitTypes::Terran_Ghost)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::NukeUnit:
			if (!unit_is(u, UnitTypes::Terran_Nuclear_Missile)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::CastNuclearStrike:
			if (!unit_is(u, UnitTypes::Terran_Nuclear_Missile)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::NukeTrack:
			if (!unit_is(u, UnitTypes::Terran_Nuclear_Missile)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::InitializeArbiter:
			if (!unit_is_arbiter(u)) return false;
			return true;
		case Orders::CloakNearbyUnits:
			if (!unit_is_arbiter(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::RightClickAction:
			return true;
		case Orders::SuicideUnit:
			if (!unit_is(u, UnitTypes::Zerg_Infested_Terran)) return false;
			return true;
		case Orders::SuicideLocation:
			if (!unit_is(u, UnitTypes::Zerg_Infested_Terran)) return false;
			return true;
		case Orders::SuicideHoldPosition:
			if (!unit_is(u, UnitTypes::Zerg_Infested_Terran) && !unit_is(u, UnitTypes::Zerg_Scourge)) return false;
			return true;
		case Orders::SelfDestructing:
			if (!unit_is(u, UnitTypes::Protoss_Scarab)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::Critter:
			if (!unit_is_critter(u)) return false;
			return true;
		case Orders::HiddenGun:
			if (!unit_is_trap(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::OpenDoor:
			if (!unit_is(u, UnitTypes::Special_Upper_Level_Door) && !unit_is(u, UnitTypes::Special_Right_Upper_Level_Door) && !unit_is(u, UnitTypes::Special_Pit_Door) && !unit_is(u, UnitTypes::Special_Right_Pit_Door)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::CloseDoor:
			if (!unit_is(u, UnitTypes::Special_Upper_Level_Door) && !unit_is(u, UnitTypes::Special_Right_Upper_Level_Door) && !unit_is(u, UnitTypes::Special_Pit_Door) && !unit_is(u, UnitTypes::Special_Right_Pit_Door)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::HideTrap:
			if (!unit_is_trap(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::RevealTrap:
			if (!unit_is_trap(u)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::MedicIdle:
			if (!unit_is(u, UnitTypes::Terran_Medic)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::MedicHeal:
			if (!unit_is(u, UnitTypes::Terran_Medic)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::HealMove:
			if (!unit_is(u, UnitTypes::Terran_Medic)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::MedicHoldPosition:
			if (!unit_is(u, UnitTypes::Terran_Medic)) return false;
			if (u_hallucination(u)) return false;
			return true;
		case Orders::CastMindControl:
			if (!unit_is(u, UnitTypes::Protoss_Dark_Archon)) return false;
			if (u_hallucination(u)) return false;
			return true;
		default:
			return false;
		}
	}

bool state_functions::unit_can_research(const unit_t* u, const tech_type_t* tech) const {
		if (!u_completed(u)) return false;
		if (u_hallucination(u)) return false;
		if (unit_is_disabled(u)) return false;
		int owner = u->owner;
		if (!player_tech_available(owner, tech->id)) return false;
		if (player_has_researched(owner, tech->id)) return false;
		if (player_is_researching(owner, tech->id)) return false;
		switch (tech->id) {
		case TechTypes::Stim_Packs:
			if (!unit_is(u, UnitTypes::Terran_Academy)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Lockdown:
			if (!unit_is(u, UnitTypes::Terran_Covert_Ops)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Spider_Mines:
			if (!unit_is(u, UnitTypes::Terran_Machine_Shop)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Tank_Siege_Mode:
			if (!unit_is(u, UnitTypes::Terran_Machine_Shop)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::EMP_Shockwave:
			if (!unit_is(u, UnitTypes::Terran_Science_Facility)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Irradiate:
			if (!unit_is(u, UnitTypes::Terran_Science_Facility)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Yamato_Gun:
			if (!unit_is(u, UnitTypes::Terran_Physics_Lab)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Cloaking_Field:
			if (!unit_is(u, UnitTypes::Terran_Control_Tower)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Personnel_Cloaking:
			if (!unit_is(u, UnitTypes::Terran_Covert_Ops)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Restoration:
			if (!unit_is(u, UnitTypes::Terran_Academy)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Optical_Flare:
			if (!unit_is(u, UnitTypes::Terran_Academy)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!u_grounded_building(u)) return false;
			return true;
		case TechTypes::Burrowing:
			if (!unit_is(u, UnitTypes::Zerg_Hatchery) && !unit_is(u, UnitTypes::Zerg_Lair) && !unit_is(u, UnitTypes::Zerg_Hive)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Spawn_Broodlings:
			if (!unit_is(u, UnitTypes::Zerg_Queens_Nest)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Parasite:
			if (!unit_is(u, UnitTypes::Zerg_Queens_Nest)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Plague:
			if (!unit_is(u, UnitTypes::Zerg_Defiler_Mound)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Consume:
			if (!unit_is(u, UnitTypes::Zerg_Defiler_Mound)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Ensnare:
			if (!unit_is(u, UnitTypes::Zerg_Queens_Nest)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Lurker_Aspect:
			if (!unit_is(u, UnitTypes::Zerg_Hydralisk_Den)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Lair) && !player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Psionic_Storm:
			if (!unit_is(u, UnitTypes::Protoss_Templar_Archives)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Hallucination:
			if (!unit_is(u, UnitTypes::Protoss_Templar_Archives)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Recall:
			if (!unit_is(u, UnitTypes::Protoss_Arbiter_Tribunal)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Stasis_Field:
			if (!unit_is(u, UnitTypes::Protoss_Arbiter_Tribunal)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Disruption_Web:
			if (!unit_is(u, UnitTypes::Protoss_Fleet_Beacon)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Mind_Control:
			if (!unit_is(u, UnitTypes::Protoss_Templar_Archives)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Feedback:
			if (!unit_is(u, UnitTypes::Protoss_Templar_Archives)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case TechTypes::Maelstrom:
			if (!unit_is(u, UnitTypes::Protoss_Templar_Archives)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		default:
			return false;
		}
	}

bool state_functions::unit_can_upgrade(const unit_t* u, const upgrade_type_t* upgrade) const {
		if (!u_completed(u)) return false;
		if (u_hallucination(u)) return false;
		if (unit_is_disabled(u)) return false;
		int owner = u->owner;
		if (player_upgrade_level(owner, upgrade->id) >= player_max_upgrade_level(u->owner, upgrade->id)) return false;
		if (player_is_upgrading(owner, upgrade->id)) return false;
		switch (upgrade->id) {
		case UpgradeTypes::Terran_Infantry_Armor:
			if (!unit_is(u, UnitTypes::Terran_Engineering_Bay)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Terran_Infantry_Armor) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Terran_Science_Facility)) return false;
			}
			return true;
		case UpgradeTypes::Terran_Vehicle_Plating:
			if (!unit_is(u, UnitTypes::Terran_Armory)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Terran_Vehicle_Plating) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Terran_Science_Facility)) return false;
			}
			return true;
		case UpgradeTypes::Terran_Ship_Plating:
			if (!unit_is(u, UnitTypes::Terran_Armory)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Terran_Ship_Plating) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Terran_Science_Facility)) return false;
			}
			return true;
		case UpgradeTypes::Zerg_Carapace:
			if (!unit_is(u, UnitTypes::Zerg_Evolution_Chamber)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			switch (player_upgrade_level(owner, UpgradeTypes::Zerg_Carapace)) {
			case 1:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Lair) && !player_has_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			case 2:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			}
			return true;
		case UpgradeTypes::Zerg_Flyer_Carapace:
			if (!unit_is(u, UnitTypes::Zerg_Spire) && !unit_is(u, UnitTypes::Zerg_Greater_Spire)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			switch (player_upgrade_level(owner, UpgradeTypes::Zerg_Flyer_Carapace)) {
			case 1:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Lair) && !player_has_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			case 2:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			}
			return true;
		case UpgradeTypes::Protoss_Ground_Armor:
			if (!unit_is(u, UnitTypes::Protoss_Forge)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Protoss_Ground_Armor) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Protoss_Templar_Archives)) return false;
			}
			return true;
		case UpgradeTypes::Protoss_Air_Armor:
			if (!unit_is(u, UnitTypes::Protoss_Cybernetics_Core)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Protoss_Air_Armor) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Protoss_Fleet_Beacon)) return false;
			}
			return true;
		case UpgradeTypes::Terran_Infantry_Weapons:
			if (!unit_is(u, UnitTypes::Terran_Engineering_Bay)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Terran_Infantry_Weapons) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Terran_Science_Facility)) return false;
			}
			return true;
		case UpgradeTypes::Terran_Vehicle_Weapons:
			if (!unit_is(u, UnitTypes::Terran_Armory)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Terran_Vehicle_Weapons) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Terran_Science_Facility)) return false;
			}
			return true;
		case UpgradeTypes::Terran_Ship_Weapons:
			if (!unit_is(u, UnitTypes::Terran_Armory)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Terran_Ship_Weapons) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Terran_Science_Facility)) return false;
			}
			return true;
		case UpgradeTypes::Zerg_Melee_Attacks:
			if (!unit_is(u, UnitTypes::Zerg_Evolution_Chamber)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			switch (player_upgrade_level(owner, UpgradeTypes::Zerg_Melee_Attacks)) {
			case 1:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Lair) && !player_has_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			case 2:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			}
			return true;
		case UpgradeTypes::Zerg_Missile_Attacks:
			if (!unit_is(u, UnitTypes::Zerg_Evolution_Chamber)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			switch (player_upgrade_level(owner, UpgradeTypes::Zerg_Missile_Attacks)) {
			case 1:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Lair) && !player_has_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			case 2:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			}
			return true;
		case UpgradeTypes::Zerg_Flyer_Attacks:
			if (!unit_is(u, UnitTypes::Zerg_Spire) && !unit_is(u, UnitTypes::Zerg_Greater_Spire)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			switch (player_upgrade_level(owner, UpgradeTypes::Zerg_Flyer_Attacks)) {
			case 1:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Lair) && !player_has_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			case 2:
				if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
				break;
			}
			return true;
		case UpgradeTypes::Protoss_Ground_Weapons:
			if (!unit_is(u, UnitTypes::Protoss_Forge)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Protoss_Ground_Weapons) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Protoss_Templar_Archives)) return false;
			}
			return true;
		case UpgradeTypes::Protoss_Air_Weapons:
			if (!unit_is(u, UnitTypes::Protoss_Cybernetics_Core)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Protoss_Air_Weapons) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Protoss_Fleet_Beacon)) return false;
			}
			return true;
		case UpgradeTypes::Protoss_Plasma_Shields:
			if (!unit_is(u, UnitTypes::Protoss_Forge)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (player_upgrade_level(owner, UpgradeTypes::Protoss_Plasma_Shields) != 0) {
				if (!player_has_completed_unit(owner, UnitTypes::Protoss_Cybernetics_Core)) return false;
			}
			return true;
		case UpgradeTypes::U_238_Shells:
			if (!unit_is(u, UnitTypes::Terran_Academy)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Ion_Thrusters:
			if (!unit_is(u, UnitTypes::Terran_Machine_Shop)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Titan_Reactor:
			if (!unit_is(u, UnitTypes::Terran_Science_Facility)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Ocular_Implants:
			if (!unit_is(u, UnitTypes::Terran_Covert_Ops)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Moebius_Reactor:
			if (!unit_is(u, UnitTypes::Terran_Covert_Ops)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Apollo_Reactor:
			if (!unit_is(u, UnitTypes::Terran_Control_Tower)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Colossus_Reactor:
			if (!unit_is(u, UnitTypes::Terran_Physics_Lab)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Ventral_Sacs:
			if (!unit_is(u, UnitTypes::Zerg_Lair) && !unit_is(u, UnitTypes::Zerg_Hive)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Antennae:
			if (!unit_is(u, UnitTypes::Zerg_Lair) && !unit_is(u, UnitTypes::Zerg_Hive)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Pneumatized_Carapace:
			if (!unit_is(u, UnitTypes::Zerg_Lair) && !unit_is(u, UnitTypes::Zerg_Hive)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Metabolic_Boost:
			if (!unit_is(u, UnitTypes::Zerg_Spawning_Pool)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Adrenal_Glands:
			if (!unit_is(u, UnitTypes::Zerg_Spawning_Pool)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Zerg_Hive)) return false;
			return true;
		case UpgradeTypes::Muscular_Augments:
			if (!unit_is(u, UnitTypes::Zerg_Hydralisk_Den)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Grooved_Spines:
			if (!unit_is(u, UnitTypes::Zerg_Hydralisk_Den)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Gamete_Meiosis:
			if (!unit_is(u, UnitTypes::Zerg_Queens_Nest)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Metasynaptic_Node:
			if (!unit_is(u, UnitTypes::Zerg_Defiler_Mound)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Singularity_Charge:
			if (!unit_is(u, UnitTypes::Protoss_Cybernetics_Core)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Leg_Enhancements:
			if (!unit_is(u, UnitTypes::Protoss_Citadel_of_Adun)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Scarab_Damage:
			if (!unit_is(u, UnitTypes::Protoss_Robotics_Support_Bay)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Reaver_Capacity:
			if (!unit_is(u, UnitTypes::Protoss_Robotics_Support_Bay)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Gravitic_Drive:
			if (!unit_is(u, UnitTypes::Protoss_Robotics_Support_Bay)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Sensor_Array:
			if (!unit_is(u, UnitTypes::Protoss_Observatory)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Gravitic_Boosters:
			if (!unit_is(u, UnitTypes::Protoss_Observatory)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Khaydarin_Amulet:
			if (!unit_is(u, UnitTypes::Protoss_Templar_Archives)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Apial_Sensors:
			if (!unit_is(u, UnitTypes::Protoss_Fleet_Beacon)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Gravitic_Thrusters:
			if (!unit_is(u, UnitTypes::Protoss_Fleet_Beacon)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Carrier_Capacity:
			if (!unit_is(u, UnitTypes::Protoss_Fleet_Beacon)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Khaydarin_Core:
			if (!unit_is(u, UnitTypes::Protoss_Arbiter_Tribunal)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Argus_Jewel:
			if (!unit_is(u, UnitTypes::Protoss_Fleet_Beacon)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Caduceus_Reactor:
			if (!unit_is(u, UnitTypes::Terran_Academy)) return false;
			if (!u_grounded_building(u)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Argus_Talisman:
			if (!unit_is(u, UnitTypes::Protoss_Templar_Archives)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Chitinous_Plating:
			if (!unit_is(u, UnitTypes::Zerg_Ultralisk_Cavern)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Anabolic_Synthesis:
			if (!unit_is(u, UnitTypes::Zerg_Ultralisk_Cavern)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			return true;
		case UpgradeTypes::Charon_Boosters:
			if (!unit_is(u, UnitTypes::Terran_Machine_Shop)) return false;
			if (unit_is_constructing(u) || unit_is_researching(u) || unit_is_upgrading(u)) return false;
			if (!player_has_completed_unit(owner, UnitTypes::Terran_Armory)) return false;
			return true;
		default:
			return false;
		}
	}

bool state_functions::unit_can_use_tech(const unit_t* u, const tech_type_t* tech) const {
		if (!u_completed(u)) return false;
		if (u_hallucination(u)) return false;
		if (unit_is_disabled(u)) return false;
		int owner = u->owner;
		if (!player_tech_available(owner, tech->id)) return false;
		switch (tech->id) {
		case TechTypes::Stim_Packs:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Stim_Packs)) return false;
			if (!unit_is_marine(u) && !unit_is_firebat(u)) return false;
			return true;
		case TechTypes::Lockdown:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Lockdown)) return false;
			if (!unit_is_ghost(u)) return false;
			return true;
		case TechTypes::Spider_Mines:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Spider_Mines)) return false;
			if (unit_spider_mine_count(u) == 0) return false;
			if (!unit_is_vulture(u)) return false;
			return true;
		case TechTypes::Scanner_Sweep:
			if (!unit_is(u, UnitTypes::Terran_Comsat_Station)) return false;
			return true;
		case TechTypes::Tank_Siege_Mode:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Tank_Siege_Mode)) return false;
			if (!unit_is_tank(u)) return false;
			return true;
		case TechTypes::EMP_Shockwave:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::EMP_Shockwave)) return false;
			if (!unit_is(u, UnitTypes::Terran_Science_Vessel) && !unit_is(u, UnitTypes::Hero_Magellan)) return false;
			return true;
		case TechTypes::Defensive_Matrix:
			if (!unit_is(u, UnitTypes::Terran_Science_Vessel) && !unit_is(u, UnitTypes::Hero_Magellan)) return false;
			return true;
		case TechTypes::Irradiate:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Irradiate)) return false;
			if (!unit_is(u, UnitTypes::Terran_Science_Vessel) && !unit_is(u, UnitTypes::Hero_Magellan)) return false;
			return true;
		case TechTypes::Yamato_Gun:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Yamato_Gun)) return false;
			if (!unit_is(u, UnitTypes::Terran_Battlecruiser) && !unit_is(u, UnitTypes::Hero_Hyperion) && !unit_is(u, UnitTypes::Hero_Norad_II) && !unit_is(u, UnitTypes::Hero_Gerard_DuGalle)) return false;
			return true;
		case TechTypes::Cloaking_Field:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Cloaking_Field)) return false;
			if (!unit_is_wraith(u)) return false;
			return true;
		case TechTypes::Personnel_Cloaking:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Personnel_Cloaking)) return false;
			if (!unit_is_ghost(u)) return false;
			return true;
		case TechTypes::Restoration:
			if (!player_has_researched(owner, TechTypes::Restoration)) return false;
			if (!unit_is(u, UnitTypes::Terran_Medic)) return false;
			return true;
		case TechTypes::Healing:
			if (!unit_is(u, UnitTypes::Terran_Medic)) return false;
			return true;
		case TechTypes::Burrowing:
			if (!ut_hero(u) && !unit_is(u, UnitTypes::Zerg_Lurker) && !player_has_researched(owner, TechTypes::Burrowing)) return false;
			if (!unit_is(u, UnitTypes::Zerg_Lurker) && !unit_is(u, UnitTypes::Zerg_Drone) && !unit_is(u, UnitTypes::Zerg_Infested_Terran) && !unit_is(u, UnitTypes::Zerg_Defiler) && !unit_is(u, UnitTypes::Zerg_Zergling) && !unit_is(u, UnitTypes::Zerg_Hydralisk) && !unit_is(u, UnitTypes::Hero_Unclean_One) && !unit_is(u, UnitTypes::Hero_Devouring_One) && !unit_is(u, UnitTypes::Hero_Hunter_Killer)) return false;
			return true;
		case TechTypes::Infestation:
			if (!unit_is_queen(u)) return false;
			return true;
		case TechTypes::Spawn_Broodlings:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Spawn_Broodlings)) return false;
			if (!unit_is_queen(u)) return false;
			return true;
		case TechTypes::Parasite:
			if (!unit_is_queen(u)) return false;
			return true;
		case TechTypes::Dark_Swarm:
			if (!unit_is_defiler(u)) return false;
			if (u_burrowed(u)) return false;
			return true;
		case TechTypes::Plague:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Plague)) return false;
			if (!unit_is_defiler(u)) return false;
			if (u_burrowed(u)) return false;
			return true;
		case TechTypes::Consume:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Consume)) return false;
			if (!unit_is_defiler(u) && !unit_is(u, UnitTypes::Hero_Infested_Duran) && !unit_is(u, UnitTypes::Hero_Infested_Kerrigan)) return false;
			if (u_burrowed(u)) return false;
			return true;
		case TechTypes::Ensnare:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Ensnare)) return false;
			if (!unit_is_queen(u) && !unit_is(u, UnitTypes::Hero_Infested_Kerrigan)) return false;
			if (u_burrowed(u)) return false;
			return true;
		case TechTypes::Psionic_Storm:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Psionic_Storm)) return false;
			if (!unit_is(u, UnitTypes::Protoss_High_Templar) && !unit_is(u, UnitTypes::Hero_Tassadar) && !unit_is(u, UnitTypes::Hero_Infested_Kerrigan)) return false;
			return true;
		case TechTypes::Hallucination:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Hallucination)) return false;
			if (!unit_is(u, UnitTypes::Protoss_High_Templar) && !unit_is(u, UnitTypes::Hero_Tassadar)) return false;
			return true;
		case TechTypes::Archon_Warp:
			if (!unit_is(u, UnitTypes::Protoss_High_Templar)) return false;
			return true;
		case TechTypes::Recall:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Recall)) return false;
			if (!unit_is_arbiter(u)) return false;
			return true;
		case TechTypes::Stasis_Field:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Stasis_Field)) return false;
			if (!unit_is_arbiter(u)) return false;
			return true;
		case TechTypes::Disruption_Web:
			if (!ut_hero(u) && !player_has_researched(owner, TechTypes::Disruption_Web)) return false;
			if (!unit_is(u, UnitTypes::Protoss_Corsair) && !unit_is(u, UnitTypes::Hero_Raszagal)) return false;
			return true;
		case TechTypes::Dark_Archon_Meld:
			if (!unit_is(u, UnitTypes::Protoss_Dark_Templar)) return false;
			return true;
		case TechTypes::Mind_Control:
			if (!player_has_researched(owner, TechTypes::Mind_Control)) return false;
			if (!unit_is(u, UnitTypes::Protoss_Dark_Archon)) return false;
			return true;
		case TechTypes::Feedback:
			if (!unit_is(u, UnitTypes::Protoss_Dark_Archon)) return false;
			return true;
		case TechTypes::Optical_Flare:
			if (!unit_is(u, UnitTypes::Terran_Medic)) return false;
			if (!player_has_researched(owner, TechTypes::Optical_Flare)) return false;
			return true;
		case TechTypes::Maelstrom:
			if (!player_has_researched(owner, TechTypes::Maelstrom)) return false;
			if (!unit_is(u, UnitTypes::Protoss_Dark_Archon)) return false;
			return true;
		case TechTypes::Lurker_Aspect:
			if (!player_has_researched(owner, TechTypes::Lurker_Aspect)) return false;
			if (!unit_is(u, UnitTypes::Zerg_Hydralisk)) return false;
			return true;
		default:
			return false;
		}
	}

bool state_functions::execute_trigger_action(execute_trigger_struct& ets, int owner, running_trigger& rt, running_trigger::action& ra, const trigger::action& a) {
		switch (a.type) {
		case 1: // victory
			if (st.players[owner].controller == player_t::controller_occupied || st.players[owner].controller == player_t::controller_computer_game) {
				ets.victory_state[owner] = 3;
			}
			return true;
		case 2: // defeat
			if (st.players[owner].controller == player_t::controller_occupied || st.players[owner].controller == player_t::controller_computer_game) {
				ets.victory_state[owner] = 2;
			}
			return true;
		case 3: // preserve trigger
			rt.flags |= 4;
			return true;
		case 4: // wait
			if (st.trigger_waiting[owner]) return false;
			if (ra.flags & 1) {
				ra.flags &= ~1;
				return true;
			}
			if (rt.flags & 0x10) return true;
			st.trigger_waiting[owner] = true;
			st.trigger_wait_timers[owner] = a.time_n;
			ra.flags |= 1;
			return false;
		case 15: // ai script
			switch (a.group2_n) {
			case 0x3069562b:
				st.shared_vision[0] |= 1 << owner;
				break;
			case 0x3169562b:
				st.shared_vision[1] |= 1 << owner;
				break;
			case 0x3269562b:
				st.shared_vision[2] |= 1 << owner;
				break;
			case 0x3369562b:
				st.shared_vision[3] |= 1 << owner;
				break;
			case 0x3469562b:
				st.shared_vision[4] |= 1 << owner;
				break;
			case 0x3569562b:
				st.shared_vision[5] |= 1 << owner;
				break;
			case 0x3669562b:
				st.shared_vision[6] |= 1 << owner;
				break;
			case 0x3769562b:
				st.shared_vision[7] |= 1 << owner;
				break;
			default:
				break;   // unknown/newer AI script id — ignore (irrelevant to melee)
			}
			return true;
		case 22: // kill unit
			for (int p : trigger_players(owner, a.group_n)) {
				int uid = a.extra_n;
				for (auto i = st.player_units[p].begin(); i != st.player_units[p].end();) {
					unit_t* u = &*i++;
					if (ut_turret(u)) continue;
					if (unit_dying(u)) continue;
					if (ut_powerup(u)) error("trigger kill unit fixme: powerup");
					if (u->owner != p) continue;
					if (uid == 229) kill_unit(u);
					else if (uid == 230) {
						if (u->unit_type->group_flags & GroupFlags::Men) kill_unit(u);
					} else if (uid == 231) {
						if (u->unit_type->group_flags & GroupFlags::Building) kill_unit(u);
					} else if (uid == 232) {
						if (u->unit_type->group_flags & GroupFlags::Factory) kill_unit(u);
					} else {
						if (unit_is(u, (UnitTypes)uid)) kill_unit(u);
					}
				}
			}
			return true;
		case 24: // remove unit
			for (int p : trigger_players(owner, a.group_n)) {
				int uid = a.extra_n;
				for (auto i = st.player_units[p].begin(); i != st.player_units[p].end();) {
					unit_t* u = &*i++;
					if (ut_turret(u)) continue;
					if (unit_dying(u)) continue;
					if (ut_powerup(u)) error("trigger kill unit fixme: powerup");
					if (u->owner != p) continue;
					bool ok = false;
					if (uid == 229) ok = true;
					else if (uid == 230) {
						if (u->unit_type->group_flags & GroupFlags::Men) ok = true;
					} else if (uid == 231) {
						if (u->unit_type->group_flags & GroupFlags::Building) ok = true;
					} else if (uid == 232) {
						if (u->unit_type->group_flags & GroupFlags::Factory) ok = true;
					} else {
						if (unit_is(u, (UnitTypes)uid)) ok = true;
					}
					if (!ok) continue;
					hide_unit(u);
					kill_unit(u);
				}
			}
			return true;
		case 25: // remove unit at location
			//for (int p : trigger_players(owner, a.group_n)) {
			if (true) {
				int uid = a.extra_n;
				std::function<void(unit_t*)> proc = [&](unit_t* u) {
					if (!unit_is_at_elevation_flags(u, st.locations[a.location - 1].elevation_flags)) return;

					if (unit_provides_space(u)) {
						for (unit_t* n : loaded_units(u)) {
							proc(n);
						}
					}
					if (ut_worker(u) && u->worker.powerup) {
						proc(u->worker.powerup);
					}

					if (ut_turret(u)) return;
					if (unit_dying(u)) return;
					if (ut_powerup(u)) error("trigger remove unit fixme: powerup");
					if (!trigger_players_pred(owner, a.group_n, u->owner)) return;
					bool ok = false;
					if (uid == 229) ok = true;
					else if (uid == 230) {
						if (u->unit_type->group_flags & GroupFlags::Men) ok = true;
					} else if (uid == 231) {
						if (u->unit_type->group_flags & GroupFlags::Building) ok = true;
					} else if (uid == 232) {
						if (u->unit_type->group_flags & GroupFlags::Factory) ok = true;
					} else {
						if (unit_is(u, (UnitTypes)uid)) ok = true;
					}
					if (!ok) return;
					hide_unit(u);
					kill_unit(u);

				};
				for (unit_t* u : find_units(st.locations.at(a.location - 1).area)) {
					proc(u);
				}
			}
			return true;
		case 26: // set resources
			for (int p : trigger_players(owner, a.group_n)) {
				if (p >= 8) continue;
				if (a.num_n == 7) {
					if (a.extra_n == 0 || a.extra_n == 2) {
						st.current_minerals[p] = a.group2_n;
						st.total_minerals_gathered[p] = a.group2_n;
					}
					if (a.extra_n == 1 || a.extra_n == 2) {
						st.current_gas[p] = a.group2_n;
						st.total_gas_gathered[p] = a.group2_n;
					}
				} else if (a.num_n == 8) {
					if (a.extra_n == 0 || a.extra_n == 2) {
						st.current_minerals[p] += a.group2_n;
						st.total_minerals_gathered[p] += a.group2_n;
					}
					if (a.extra_n == 1 || a.extra_n == 2) {
						st.current_gas[p] += a.group2_n;
						st.total_gas_gathered[p] += a.group2_n;
					}
				} else if (a.num_n == 8) {
					if (a.extra_n == 0 || a.extra_n == 2) {
						if (st.current_minerals[p] < a.group2_n) st.current_minerals[p] = 0;
						else st.current_minerals[p] -= a.group2_n;
					}
					if (a.extra_n == 1 || a.extra_n == 2) {
						if (st.current_gas[p] < a.group2_n) st.current_gas[p] = 0;
						else st.current_gas[p] -= a.group2_n;
					}
				}
			}
			return true;
		case 38: // move location
			if (true) {
				auto& loc = st.locations.at(a.location - 1);
				xy pos = (loc.area.from + loc.area.to) / 2;
				unit_t* u = trigger_find_unit(owner, loc, a.group_n, a.extra_n);
				if (u) pos = u->sprite->position;
				auto& target_loc = st.locations.at(a.group2_n - 1);
				xy diff = pos - (loc.area.from + loc.area.to) / 2;
				xy from = target_loc.area.from + diff;
				xy to = target_loc.area.to + diff;
				if (from.x < 0) {
					to.x -= from.x;
					from.x = 0;
				}
				if (from.y < 0) {
					to.y -= from.y;
					from.y = 0;
				}
				if (to.x >= (int)game_st.map_width) {
					from.x += (int)game_st.map_width - 1 - to.x;
					to.x = (int)game_st.map_width - 1;
				}
				if (to.y >= (int)game_st.map_height) {
					from.y += (int)game_st.map_height - 1 - to.y;
					to.y = (int)game_st.map_height - 1;
				}
				target_loc.area.from = from;
				target_loc.area.to = to;
			}
			return true;
		case 44: // create unit
			for (int p : trigger_players(owner, a.group_n)) {
				const unit_type_t* ut = get_unit_type((UnitTypes)a.extra_n);
				if (unit_is_mineral_field(ut) || unit_is(ut, UnitTypes::Resource_Vespene_Geyser)) p = 11;
				auto& loc = st.locations.at(a.location - 1);
				xy pos = (loc.area.from + loc.area.to) / 2;
				for (int i = 0; i != a.num_n; ++i) {
					trigger_create_unit(ut, pos, p);
				}
			}
			return true;
		case 46: // order
			for (unit_t* u : find_units(st.locations.at(a.location - 1).area)) {
				if (!trigger_players_pred(owner, a.group_n, u->owner)) continue;
				if (!unit_is_at_elevation_flags(u, st.locations[a.location - 1].elevation_flags)) continue;
				if (ut_building(u)) {
					if (u->order_type->id == Orders::BuildingLand || u->order_type->id == Orders::BuildingLiftoff) continue;
				}
				if (!u_can_move(u)) continue;
				if (unit_is(u, UnitTypes::Terran_Nuclear_Missile)) continue;
				if (unit_is_fighter(u)) continue;
				if (unit_is_rescuable(u)) continue;
				bool ok = false;
				if (a.extra_n == 229) ok = true;
				else if (a.extra_n == 230) ok = (u->unit_type->group_flags & GroupFlags::Men) != 0;
				else if (a.extra_n == 231) ok = (u->unit_type->group_flags & GroupFlags::Building) != 0;
				else if (a.extra_n == 232) ok = (u->unit_type->group_flags & GroupFlags::Factory) != 0;
				else ok = (int)u->unit_type->id == a.extra_n;
				if (!ok) continue;
				Orders o = Orders::Nothing;
				if (a.num_n == 0) o = Orders::Move;
				else if (a.num_n == 1) o = Orders::Patrol;
				else if (a.num_n == 2) o = Orders::AttackMove;
				const order_type_t* order = get_order_type(o);
				auto& target_loc = st.locations.at(a.group2_n - 1);
				xy target_pos = (target_loc.area.from + target_loc.area.to) / 2;
				if (u_burrowed(u)) {
					unburrow_unit(u);
					set_queued_order(u, false, order, target_pos);
				} else {
					if (!unit_can_receive_order(u, order, u->owner)) continue;
					set_unit_order(u, order, target_pos);
				}
			}
			return true;
		case 52: // set unit resources
			for (unit_t* u : find_units(st.locations.at(a.location - 1).area)) {
				if (!trigger_players_pred(owner, a.group_n, u->owner)) continue;
				if (!unit_is_at_elevation_flags(u, st.locations[a.location - 1].elevation_flags)) continue;
				set_unit_resources(u, a.group2_n);
			}
			return true;
		default:
			// Unknown or newer (e.g. Remastered) trigger action: skip it and continue
			// rather than aborting the whole game, so such maps still run.
			return true;
		}
	}

} // namespace bwgame
