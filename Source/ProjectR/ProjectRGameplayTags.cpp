#include "ProjectRGameplayTags.h"

namespace ProjectRGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_AI_Attack, "Event.AI.Attack", "Shared enemy attack trigger.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(AI_State_Combat, "AI.State.Combat", "Combat linked subtree override key.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_BasicAttack, "Ability.BasicAttack", "Basic attack ability.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Skill, "Ability.Skill", "Skill ability group.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Dodge, "Ability.Dodge", "Dodge ability.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_HitReact, "Ability.HitReact", "Hit reaction ability (player and enemies).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Hit_React, "Event.Hit.React", "Non-lethal damage reaction event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_SuperArmor, "Status.SuperArmor", "Damage applies without hit stun.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_Invincible, "Status.Invincible", "Rejects incoming damage.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_BattleShout, "Status.BattleShout", "Battle shout buff is active on its caster.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_Weaken, "Status.Weaken", "Weaken debuff is active on the target.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_Dodge, "Cooldown.Dodge", "Blocks dodge during its cooldown.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_Skill_Q, "Cooldown.Skill.Q", "Blocks skill Q during its cooldown.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_Skill_W, "Cooldown.Skill.W", "Blocks skill W during its cooldown.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_Skill_E, "Cooldown.Skill.E", "Blocks skill E during its cooldown.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Cooldown_Skill_R, "Cooldown.Skill.R", "Blocks skill R during its cooldown.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_Cooldown, "SetByCaller.Cooldown", "Cooldown duration supplied by the ability.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_Duration, "SetByCaller.Duration", "Timed effect duration in seconds.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_BaseDamageRate, "SetByCaller.BaseDamageRate", "Base damage bonus or multiplier supplied by the effect spec.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_AttackSpeedRate, "SetByCaller.AttackSpeedRate", "Basic attack speed bonus supplied by the effect spec.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_Damage, "SetByCaller.Damage", "Damage amount supplied by the effect spec.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Damage_Extra, "Damage.Extra", "On-hit extra damage: no hit react, separate damage number.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Damage_Area, "Damage.Area", "Ground area damage; ignores front guard.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Damage_Periodic, "Damage.Periodic", "Damage over time; ignores front guard.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "State.Dead", "Dead character; blocks abilities and damage.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_BasicAttack, "State.BasicAttack", "Basic attack action state.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Aiming, "State.Aiming", "Aiming action state.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Casting, "State.Casting", "Casting action state.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dodge, "State.Dodge", "Dodge action state.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Phase_BasicAttack_Approach, "Phase.BasicAttack.Approach", "Basic attack approach phase.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Phase_BasicAttack_Swing, "Phase.BasicAttack.Swing", "Basic attack swing phase.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Block_Move, "Block.Move", "Blocks movement.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_HitStun, "Status.HitStun", "Hit stun blocks combat actions.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Status_Stun, "Status.Stun", "Reserved stun status.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_BasicAttack, "Event.Input.BasicAttack", "Basic attack input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_Skill_Q, "Event.Input.Skill.Q", "Q skill input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_Skill_W, "Event.Input.Skill.W", "W skill input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_Skill_E, "Event.Input.Skill.E", "E skill input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_Skill_R, "Event.Input.Skill.R", "R skill input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_Dodge, "Event.Input.Dodge", "Dodge input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_Confirm, "Event.Input.Confirm", "Confirm input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_Cancel, "Event.Input.Cancel", "Cancel input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_MoveRequested, "Event.Input.MoveRequested", "MoveRequested input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Input_AttackReleased, "Event.Input.AttackReleased", "AttackReleased input event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Montage_HitWindowBegin, "Event.Montage.HitWindowBegin", "Montage hit window begin event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Montage_HitWindowEnd, "Event.Montage.HitWindowEnd", "Montage hit window end event.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Target_Died, "Event.Target.Died", "Target death event.");
}
