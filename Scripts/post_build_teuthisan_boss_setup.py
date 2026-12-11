# Run once AFTER rebuilding the C++ module (NightmareRPGEditor) and restarting the editor on LV_2:
#   python Scripts/ue_run.py Scripts/post_build_teuthisan_boss_setup.py
#
# What it does (idempotent - safe to run again):
#  1. Reparents BP_NightMareTeuthisan -> ATeuthisanEnemy (pattern attacks, timed hit windows, roar,
#     directional hit reacts, 2 death variants), compiles, saves.
#  2. Verifies BP_BossEnemy (Sevarog) now resolves its native parent ABossEnemy and that its
#     pre-built pattern data is intact. It does NOT edit or save the boss Blueprint.
#  3. Places/updates "Boss_Sevarog_GrandArena" in the focal center-back of
#     LV2_DeepExpansion/5_GrandArena, snapped to the floor, facing the airlock entrance.
#  4. Rebuilds navigation, re-checks the airlock -> boss path, saves LV_2 only.
#
# If the module has not been rebuilt yet it only runs a read-only preflight and exits.
import math
import unreal

EAL = unreal.EditorAssetLibrary
BEL = unreal.BlueprintEditorLibrary
NS = unreal.NavigationSystemV1

MAP = "/Game/Map/LV_2"
TEUTH_BP = "/Game/Enemy/NormalEnemy_Teuthisan/BP_NightMareTeuthisan"
BOSS_BP = "/Game/Enemy/BossEnemy_Sevarog/BP_BossEnemy"
BOSS_LABEL = "Boss_Sevarog_GrandArena"
BOSS_FOLDER = "LV2_DeepExpansion/5_GrandArena/Boss"
# 900uu in front of the S4FA_CoreMachine cluster on the airlock->core axis (axis yaw -41.6)
BOSS_XY = (-14832.0, 14615.0)
ARENA_ENTRANCE = unreal.Vector(-18827.0, 18162.0, -140.0)   # airlock threshold (Teuthisan_05_AirlockGate)

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def floor_z(x, y, z_from=400.0):
    hits = unreal.SystemLibrary.line_trace_multi(
        world, unreal.Vector(x, y, z_from), unreal.Vector(x, y, z_from - 1200),
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True) or []
    for h in hits:
        t = h.to_tuple()
        actor, normal, loc = t[9], t[6], t[4]
        if actor and not isinstance(actor, unreal.Pawn) and normal.z >= 0.7:
            return loc.z
    return None


def nav_point(v, ext=(150, 150, 250)):
    q = NS.project_point_to_navigation(world, v, None, None, unreal.Vector(*ext))
    return q if (q is not None and not (q.x == 0 and q.y == 0 and q.z == 0)) else None


def facing_yaw():
    return math.degrees(math.atan2(ARENA_ENTRANCE.y - BOSS_XY[1], ARENA_ENTRANCE.x - BOSS_XY[0]))


def name_of(o):
    return o.get_name() if o else None


# ---------------------------------------------------------------- 0. module / map check
if world.get_outermost().get_name() != MAP:
    raise RuntimeError("Open %s in the editor first (current: %s)" % (MAP, world.get_outermost().get_name()))

if not (hasattr(unreal, "TeuthisanEnemy") and hasattr(unreal, "BossEnemy")):
    print("PREFLIGHT ONLY: ATeuthisanEnemy / ABossEnemy are not in the loaded NightmareRPG module.")
    print("  Close the editor, build NightmareRPGEditor Win64 Development, reopen LV_2, run this again.")
    fz = floor_z(*BOSS_XY)
    q = nav_point(unreal.Vector(BOSS_XY[0], BOSS_XY[1], (fz or -142) + 20))
    print("  boss spot floor z=%s nav=%s facing yaw=%.1f" % (fz, q, facing_yaw()))
    raise SystemExit(0)

# ---------------------------------------------------------------- 1. Teuthisan -> ATeuthisanEnemy
teuth = unreal.load_asset(TEUTH_BP)
teuth_class = unreal.TeuthisanEnemy.static_class()
if not unreal.MathLibrary.class_is_child_of(teuth.generated_class(), teuth_class):
    print("[Teuthisan] reparenting BP_NightMareTeuthisan -> TeuthisanEnemy")
    BEL.reparent_blueprint(teuth, teuth_class)
BEL.compile_blueprint(teuth)
status = teuth.get_editor_property("status")
cdo = unreal.get_default_object(teuth.generated_class())
patterns = cdo.get_editor_property("AttackPatterns")
print("[Teuthisan] status=%s patterns=%d" % (status, len(patterns)))
missing = []
for p in patterns:
    steps = p.get_editor_property("steps")
    print("   %-13s range %4.0f-%4.0f w=%.1f cd=%4.1fs steps=%s" % (
        p.get_editor_property("name"), p.get_editor_property("min_range"), p.get_editor_property("max_range"),
        p.get_editor_property("weight"), p.get_editor_property("cooldown"),
        ["%s@%.2fs/%gdmg" % (name_of(s.get_editor_property("montage")), s.get_editor_property("hit_time"), s.get_editor_property("damage")) for s in steps]))
    missing += [p.get_editor_property("name") for s in steps if not s.get_editor_property("montage")]
for prop in ("RoarMontage", "HitFrontMontage", "HitBackMontage", "HitLeftMontage", "HitRightMontage"):
    if not cdo.get_editor_property(prop):
        missing.append(prop)
print("   death variants:", [name_of(m) for m in cdo.get_editor_property("DeathMontageVariants")])
if status != unreal.BlueprintStatus.BS_UP_TO_DATE or missing:
    raise RuntimeError("Teuthisan setup incomplete: status=%s missing=%s" % (status, missing))
EAL.save_loaded_asset(teuth, False)

# ---------------------------------------------------------------- 1b. Whisper hit-react re-trigger cooldown
# HitReactCooldown is new in EnemyBase (default 0 = old behaviour, kept for Sevarog). Regular enemies: 0.6s.
whisper = unreal.load_asset("/Game/Enemy/NormalEnemy_Whisper/BP_NightmareWhisper")
wcdo = unreal.get_default_object(whisper.generated_class())
if abs(wcdo.get_editor_property("HitReactCooldown") - 0.6) > 1e-4:
    wcdo.set_editor_property("HitReactCooldown", 0.6)
    BEL.compile_blueprint(whisper)
    EAL.save_loaded_asset(whisper, False)
print("[Whisper] HitReactCooldown=%.2f HitStaggerTime=%.2f" % (
    wcdo.get_editor_property("HitReactCooldown"), wcdo.get_editor_property("HitStaggerTime")))
print("[Teuthisan] HitReactCooldown=%.2f HitStaggerTime=%.2f" % (
    cdo.get_editor_property("HitReactCooldown"), cdo.get_editor_property("HitStaggerTime")))

# ---------------------------------------------------------------- 2. Sevarog verification (read-only)
boss_bp = unreal.load_asset(BOSS_BP)
boss_class = boss_bp.generated_class()
if not boss_class or not unreal.MathLibrary.class_is_child_of(boss_class, unreal.BossEnemy.static_class()):
    raise RuntimeError("BP_BossEnemy still does not resolve ABossEnemy - was the module rebuilt?")
bstatus = boss_bp.get_editor_property("status")
if bstatus != unreal.BlueprintStatus.BS_UP_TO_DATE:
    BEL.compile_blueprint(boss_bp)          # in-memory only; the asset is never saved by this script
    bstatus = boss_bp.get_editor_property("status")
bcdo = unreal.get_default_object(boss_class)
print("[Sevarog] status=%s" % bstatus)
for prop in ("MaxHP", "AttackDamage", "AttackRange", "AttackCooldown", "SpecialAttackDamage", "SpecialAttackCooldown",
             "DaydreamHPThreshold", "MaxLucidityStacks"):
    print("   %-22s %s" % (prop, bcdo.get_editor_property(prop)))
print("   AttackMontages        ", [name_of(m) for m in bcdo.get_editor_property("AttackMontages")])
print("   HitMontages           ", [name_of(m) for m in bcdo.get_editor_property("HitMontages")])
print("   DeathMontage          ", name_of(bcdo.get_editor_property("DeathMontage")))
print("   SpecialAttackMontage  ", name_of(bcdo.get_editor_property("SpecialAttackMontage")))
print("   AIControllerClass     ", name_of(bcdo.get_editor_property("ai_controller_class")))
print("   AutoPossessAI         ", bcdo.get_editor_property("auto_possess_ai"))
if bstatus != unreal.BlueprintStatus.BS_UP_TO_DATE:
    raise RuntimeError("BP_BossEnemy does not compile cleanly - check the Blueprint before placing it")

# ---------------------------------------------------------------- 3. place / update the boss
cap = bcdo.get_editor_property("capsule_component")
half = cap.get_editor_property("capsule_half_height") * cap.get_editor_property("relative_scale3d").z
radius = cap.get_editor_property("capsule_radius") * cap.get_editor_property("relative_scale3d").x
fz = floor_z(*BOSS_XY)
if fz is None:
    raise RuntimeError("No arena floor under the boss spot")
loc = unreal.Vector(BOSS_XY[0], BOSS_XY[1], fz + half + 1.0)
rot = unreal.Rotator(0.0, 0.0, facing_yaw())

boss = next((a for a in EAS.get_all_level_actors() if a.get_actor_label() == BOSS_LABEL), None)
if boss is None:
    boss = EAS.spawn_actor_from_class(boss_class, loc, rot)
    boss.set_actor_label(BOSS_LABEL)
else:
    boss.set_actor_location(loc, False, False)
    boss.set_actor_rotation(rot, False)
boss.set_folder_path(BOSS_FOLDER)
boss.set_editor_property("hidden", False)
boss.set_editor_property("auto_possess_ai", unreal.AutoPossessAI.PLACED_IN_WORLD_OR_SPAWNED)
if not boss.get_editor_property("ai_controller_class"):
    boss.set_editor_property("ai_controller_class", unreal.EnemyAIController.static_class())

overlaps = unreal.SystemLibrary.capsule_overlap_actors(
    world, loc, radius - 2, half - 2,
    [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2], None, [boss]) or []
print("[Sevarog] placed %s at (%.1f, %.1f, %.2f) yaw %.1f  capsule r=%.0f h=%.0f  overlaps=%s" % (
    BOSS_LABEL, loc.x, loc.y, loc.z, rot.yaw, radius, half, [a.get_actor_label() for a in overlaps]))

# ---------------------------------------------------------------- 4. navigation + save
unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
q = nav_point(unreal.Vector(loc.x, loc.y, fz + 20))
path = NS.find_path_to_location_synchronously(world, nav_point(ARENA_ENTRANCE), q) if q else None
print("[Nav] boss on navmesh=%s  airlock->boss path valid=%s partial=%s len=%.0f" % (
    q is not None, path.is_valid() if path else None, path.is_partial() if path else None, path.get_path_length() if path else -1))

lvl = world.get_outermost().get_name()
dirty = list(unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()) + list(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())
to_save = [p for p in dirty if p.get_name() == lvl or p.get_name().startswith("/Game/__ExternalActors__/Map/LV_2")]
print("[Save]", [p.get_name() for p in to_save], unreal.EditorLoadingAndSavingUtils.save_packages(to_save, True) if to_save else "nothing dirty")
print("Done.")
