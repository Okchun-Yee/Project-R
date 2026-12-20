# GUIDE-ContentStructure

Version: 0.7 (2026-12-20). Folder layout and asset naming under `Content/`.

Based on the Allar Unreal Engine style guide (https://github.com/Allar/ue5-style-guide, section 1 "Asset Naming Conventions" and section 2 "Content Directory Structure"), adapted for this project. Where this guide and the style guide differ, this guide applies.

Agents never modify `Content/**` (AGENTS.md §3-1). The developer creates, moves, and saves assets; agents read this guide to name asset paths in task files and to check references.

## 1. Layout

```
Content/
  ProjectR/                 Every project-specific asset
    Core/                   Blueprint children of the core C++ classes (GameMode, Character, PlayerController)
    Input/                  Input actions and mapping contexts
    Abilities/              Ability sets; later ability, effect, and cue Blueprints
      DataTable/            Data tables read by abilities, for example DT_HitFeedback
    AI/                     StateTrees shared by several enemies (common tree, combat subtrees); a tree used by one enemy lives in that enemy's folder
    Characters/
      Player/
      Enemy/
    UI/
    Maps/                   Every map, in subfolders if needed
    Sounds/                 Sounds shared across features: hit, swing, UI
      Combat/               Swing and hit sounds; concurrency settings (`SCON_`)
        Cues/               `SC_` cues that play the waves
        Waves/              `SW_` waves imported from `SourceAssets/`
    Vfx/                    Niagara systems and effect types shared across features
    Material/               Shared materials not owned by one feature: master materials, material functions, utility textures
  KayKit/                   KayKit asset packs (CC0), shared Rig_Medium skeleton; see the exception in §2
  Characters/Mannequins/    UE template content (kept outside ProjectR/)
  LevelPrototyping/         UE template content
  Variant_*/                UE template content (reference only, see AGENTS.md §1)
  Developers/<user>/        Personal experiments, never referenced by project assets
```

(User Decision: 2026-12-08: top-level folder `ProjectR`.)

## 2. Folder Rules

- Folder names are PascalCase, with no spaces and only `A-Z`, `a-z`, `0-9`, and `_`.
- Group by feature, not by asset type. Do not create `Assets`, `Meshes`, `Textures`, or `Materials` folders inside a feature folder; asset prefixes and Content Browser filters already separate types. A character's meshes, animations, and materials live in that character's folder. The one exception is the top-level `ProjectR/Material/` for materials shared across features (the style guide's `MaterialLibrary`). (User Decision: 2026-12-08) A second exception is the top-level `ProjectR/Sounds/` for sounds shared across features. Source `.wav` files stay outside `Content/`, in `SourceAssets/` (see §5); only the imported assets are kept there. (User Decision: 2026-12-19; source folder 2026-12-20) A third exception is the top-level `ProjectR/Vfx/` for effects shared across features. Effects copied from a marketplace pack go there before they are changed. (User Decision: 2026-12-19)
- Template, sample, and marketplace content stays in its own top-level folder outside `ProjectR/`. Copy an asset into `ProjectR/` before changing it for the project.
- Exception, `KayKit/`: import-level changes are made in place, not on copies. These are renaming and moving the imported assets, the shared skeleton, retargeting and root motion settings on animation sequences, import settings, and reimport. Project assets built on top of KayKit (montages, Anim Blueprints, material instances, Blueprints) are created under `ProjectR/`. Edits to the mesh or animation data itself are made in an external tool and reimported over the same asset, keeping the shared skeleton `SKEL_KayKit_RigMedium`. (User Decision: 2026-12-08)
- KayKit attachments: the top bone `Rig_Medium` of `SKEL_KayKit_RigMedium` has a world scale of 100 (the FBX metre-to-centimetre conversion), so every bone below it does too. Anything attached to a KayKit character (weapons, props, effects) goes on a socket of the shared skeleton with a relative scale of 0.01, never directly on a bone and never on a same-named mesh socket, which would override the skeleton socket. Current sockets: `WeaponSocket_R` on `handslot_r`. The Interchange and legacy FBX importers, Offset Uniform Scale, and the glTF files did not remove the scale. (User Decision: 2026-12-09)
- A project asset never references an asset under `Developers/`. When a developer test asset becomes needed by a project asset, move it into `ProjectR/` first.
- No empty folders. Delete a folder when its last asset moves out.
- An asset under `ProjectR/` that is referenced from `Config/*.ini` (for example the default GameMode or startup map) needs the `.ini` updated in the same change when it moves. `Config/**` is a protected path (AGENTS.md §3-1).

## 3. Asset Naming

Pattern: `Prefix_BaseAssetName_Variant`. Base names are PascalCase.

| Asset type | Prefix | Example |
|---|---|---|
| Blueprint (actor, character, controller, game mode) | `BP_` | `BP_ProjectRCharacter` |
| Data Asset (any `UDataAsset` / `UPrimaryDataAsset` subclass) | `DA_` | `DA_AbilitySet_Player` |
| Data Table | `DT_` | `DT_EnemyStats` |
| Input Action | `IA_` | `IA_Move` |
| Input Mapping Context | `IMC_` | `IMC_Default` |
| Widget Blueprint | `WBP_` | `WBP_HUD` |
| Material / Material Instance | `M_` / `MI_` | `M_Character`, `MI_Character_Red` |
| Static Mesh / Skeletal Mesh | `SM_` / `SK_` | `SM_Crate`, `SK_Mannequin` |
| Skeleton | `SKEL_` | `SKEL_KayKit_RigMedium` |
| Physics Asset | `PHYS_` | `PHYS_Knight` |
| Texture | `T_` | `T_Crate_D` |
| Animation Sequence / Montage / Anim Blueprint | `AS_` / `AM_` / `ABP_` | `AM_BasicAttack` |
| Gameplay Ability / Effect / Cue Notify Blueprint | `GA_` / `GE_` / `GCN_` | `GA_BasicAttack` |
| Niagara System | `NS_` | `NS_Hit` |
| Sound Wave / Sound Cue / Sound Concurrency | `SW_` / `SC_` / `SCON_` | `SW_Swing_Light_01`, `SC_Swing_Light`, `SCON_Hit` |
| Map | `Lvl_` (template convention), inside `Maps/` | `Lvl_Arena01` |
| State Tree | `ST_` | `ST_Enemy_Common` |

(User Decision: 2026-12-08: `DA_` for every data asset, `DT_` for data tables.)
(User Decision: 2026-12-11: `ST_` for State Trees; shared enemy trees in `ProjectR/AI/`; enemy folder is `Characters/Enemy/`.)

- A data asset name continues with its class role so assets of different classes stay apart: `DA_AbilitySet_*` for `UProjectRAbilitySet`.
- Gameplay ability, effect, and cue Blueprints use `GA_`, `GE_`, and `GCN_` (the Lyra sample convention). A Blueprint that only fills in a C++ ability class takes the C++ name without the `ProjectRAbility_` part: `GA_BasicAttack` for `UProjectRAbility_BasicAttack`. (User Decision: 2026-12-09)
- Sounds are named by use, not by source pack. `Light` and `Heavy` match the hit feedback grades, and waves of one set are numbered from `_01`. (User Decision: 2026-12-20)
- Map names: the style guide leaves maps without a prefix. This project keeps the template's `Lvl_` form (`Lvl_TopDown`) until the developer decides otherwise.

## 4. Moving Assets

The project assets were moved from the template folder `Content/TopDown/` into `ProjectR/` on 2026-12-08. Any later move follows the same order, as one change that is not mixed with a feature:

1. Check out every `Config/*.ini` file that names the asset path (`p4 edit`; do not overwrite the read-only file).
2. Move the assets in the editor. The warning "Source code, config INI, and text files may need Find/Replace" is expected when an `.ini` names the asset; continue.
3. Update the `.ini` paths **before** fixing up redirectors. Until then the redirectors keep the old paths working.
4. Run Fix Up Redirectors on the old folder. It re-saves every asset that still references the old path and deletes the redirectors. Do not delete redirectors by hand: referencing assets would break.
5. Delete the empty old folders, including the level's `__ExternalActors__/<old path>` and `__ExternalObjects__/<old path>` folders.
6. Claude checks that no asset or `.ini` references the old path, that `p4 reconcile -n` is clean, and that PIE starts with the expected GameMode. The changelist description lists the `.ini` changes (AGENTS.md §10).

## 5. Sounds and Source Files

(User Decision: 2026-12-20)

```
SourceAssets/
  Audio/
    OGA_Swishes/            Unpacked download and LICENSE.txt
    OGA_HitsPunches/
    OGA_SlightScreams/
```

- Packs downloaded as plain audio files are unpacked into `SourceAssets/Audio/<Source>_<Pack>/` with a `LICENSE.txt` that names the source page and the license. `SourceAssets/` is in Perforce but not in the public mirror.
- Import only the sounds that are used, from `SourceAssets/` into `ProjectR/Sounds/Combat/Waves/`; their cues go into `ProjectR/Sounds/Combat/Cues/`. This split by type applies to sounds only, because one cue uses several waves. (User Decision: 2026-12-20) Do not copy audio files into `Content/` with a file manager. Keep the source folder in place, because Reimport uses its path.
- Fab packs are added from the editor and keep their own top-level folder under `Content/`. Cues may reference their waves directly; copy a wave into `ProjectR/Sounds/` only to change it.
- Montages and `DT_HitFeedback` reference the `SC_` cue, not a wave. The cue holds the random choice and the pitch variation, so a sound can be replaced without touching its users.
