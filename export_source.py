# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 TheSameEli
"""Export a new, source-only directory for a separate repository (never publishes)."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parent
# Deliberate allowlist: no bin/, generated artwork, old packages or user audio.
SOURCE_FILES = (
    'AUTHORS.md', '.gitignore', '.clang-format', '.editorconfig', 'README.md', 'LICENSE', 'THIRD_PARTY.md', 'requirements.txt',
    'compatibility.json', 'abi-516.1688.json', 'abi-516.1694.json', 'byond_abi.h', 'volume.h', 'volume.cpp',
    'first_person.h', 'first_person.cpp', 'lighting_shader.h', 'win_handle.h', 'env_path.h',
    'probe.cpp', 'launch.cpp', 'asset_utils.py', 'compile_geometry.py',
    'compile_views.py', 'views.rc', 'views-resource.cmd', 'directional_views.h',
    'compile_structures.py', 'structure_models.h', 'structure_meshes.py', 'structure_glb.py',
    'compile_machinery.py', 'machinery_meshes.py', 'models/machinery.json',
    'door_meshes.py', 'station_devices.py', 'facility_meshes.py', 'industrial_meshes.py',
    'process_meshes.py', 'research_meshes.py', 'service_meshes.py', 'flag_meshes.py', 'flora_meshes.py',
    'models/primera.json', 'extract_structures.py', 'structure_parts.py','preview_structures.py',
    'check_asset_geometry.py', 'check_first_person.cpp', 'check_first_person.cmd', 'check_model_facing.h', 'prepare_facing_qa.py',
    'check_mannequin_qa.h', 'prepare_mannequin_qa.py', 'mannequin_qa.py', 'test_mannequin_qa.py',
    'prepare_assistant_stage_qa.py', 'test_assistant_stage_qa.py', 'tests/assistant_stage_plan.json', 'prepare_clown_stage_qa.py', 'test_clown_stage_qa.py', 'tests/clown_stage_plan.json', 'docs/MANNEQUIN_QA.md', 'docs/DEVELOPMENT_LOG.md', 'docs/ITERATION_2027-01-02.md',
    'Launcher.cs', 'Launcher.xaml', 'Skyline.cs', 'LauncherTests.cs', 'build-launcher.cmd', 'Installer.wxs',
    'package_release.py', 'BUILD.md', 'ss13_3d.ico', 'ASSET_CREDITS.txt',
    'test_tools.py', 'test_direction_art.py', 'decode_scene.py', 'inspect_live_assets.py', 'export_source.py',
    'build.cmd', 'msvc-env.cmd', 'portable-msvc-env.cmd', 'cl.cmd', 'Start-Mod.cmd', 'Start-NativeClient.ps1',
    'Play-Primera3D.ps1', 'docs/RENDERING.md',
    'character_headwear_neutral.h', 'check_rear_headwear.h', 'character_model.h', 'character_clothing.h', 'character_layers.h', 'character_backpack.h', 'character_headset.h', 'check_headset_geometry.h', 'character_mask.h', 'check_character_mask.h', 'character_backpack_geometry.h', 'character_fallback.h', 'character_reason_details.h', 'character_reason_report.h', 'test_character_reason_details.cpp', 'test_character_reason_report.cpp', 'character_hair.h', 'compile_character_layers.py',
    'hair_eye_cover.py', 'hair_eye_cover.h', 'test_hair_eye_cover.py', 'test_hair_eye_cover.cpp',
    'gags_source_recipes.py', 'character_gags_material.h', 'check_backpack_overprint.h', 'check_backpack_overprint_sources.py',
    'tests/check_backpack_overprint_sources.cpp', 'check_gags_material_matrix.cpp', 'gags_material_matrix.py', 'test_gags_material_runtime.py',
    'test_gags_mesh_cache.cpp', 'check_headwear_tint.cpp', 'test_headwear_tint.py', 'prepare_headwear_tint_qa.py',
    'prepare_bartender_smoke.py', 'docs/BACKPACK_SURFACE_PAINT.md', 'docs/HEADWEAR_EXACT_TINT.md', 'docs/DOT_2027-01-02.md', 'audit_mask_sprint_delta.py', 'check_gags_mesh_projection.cpp', 'check_messenger_alias_ownership.py', 'prepare_bartender_palette_qa.py', 'docs/DOT_2027-01-02_STAGE2.md', 'check_gags_residual_sources.py', 'docs/GAGS_RESIDUAL_SOURCE_AUDIT.md', 'check_skirt_source_geometry.py', 'tests/check_skirt_source_geometry.cpp', 'prepare_fit_palette_qa.py', 'test_fit_palette_qa.py', 'docs/SPRINT3_QA.md', 'docs/DOT_2027-01-02_STAGE3.md', 'audit_worn_recipe_inventory.py', 'check_gags_recipe_coverage_sources.py', 'check_garment_profile_sources.py', 'tests/check_garment_profile_sources.cpp', 'check_headwear_coverage_sources.py', 'docs/GAGS_RECIPE_SOURCE_CENSUS.md', 'docs/GAGS_SOURCE_COVERAGE.json', 'docs/HEADWEAR_COVERAGE_SOURCE_TRIAGE.md', 'prepare_recipe_matrix_qa.py', 'test_recipe_matrix_qa.py', 'tests/recipe_matrix_stage4.json', 'docs/SPRINT4_QA.md', 'docs/DOT_2027-01-02_STAGE4.md', 'character_linked_footwear.h', 'character_wide_headwear.h', 'check_linked_footwear_sources.py', 'test_linked_footwear.cpp', 'test_wide_headwear_sources.py', 'tests/check_wide_headwear_geometry.cpp', 'docs/WIDE_HEADWEAR_SOURCE_PROFILE.md', 'prepare_fancy_hat_receipts.py', 'prepare_residual_alpha_qa.py', 'tests/recipe_matrix_stage5.json', 'tests/stage5_chain_cut_migration.json', 'docs/SPRINT5_QA.md', 'docs/DOT_2027-01-02_STAGE5.md', 'benchmark_gags_mixed.py', 'character_draped_coat.h', 'character_kitty_headwear.h', 'check_draped_coat_sources.py', 'docs/DRAPED_COAT_SOURCE_PROFILE.md', 'docs/NEXT_WORN_RECIPE_BATCHES.md', 'docs/SPRINT6_QA.md', 'prepare_fractional_logo_qa.py', 'prepare_kitty_receipts.py', 'prepare_reviewed_cut_receipts.py', 'test_draped_coat.cpp', 'test_gags_mixed_runtime.py', 'test_kitty_headwear_sources.py', 'tests/check_kitty_headwear_geometry.cpp', 'tests/recipe_matrix_stage6.json', 'tests/stage6_trench_cut_review.json', 'docs/DOT_2027-01-02_STAGE6.md', 'test_sprint2_qa.py', 'docs/SPRINT2_QA.md', 'docs/GAGS_MATERIAL_MATRIX.md', 'test_gags_material_matrix.py',
    'compile_clothing_presets.py', 'character_presets.h', 'character_preset_types.h', 'character_preset_reference.h', 'test_clothing_presets.py',
    'prepare_gags_qa.py', 'check_gags_renderer.h', 'gags_qa.py', 'tests/gags_qa_plan.json',
    'prepare_eye_qa.py', 'check_eye_qa.h', 'eye_qa.py', 'check_eye_shape_qa.h', 'eye_shape_qa.py', 'prepare_hair_eye_qa.py', 'hair_eye_qa.py', 'docs/HAIR_EYE_AUDIT.csv', 'docs/HAIR_EYE_AUDIT.json', 'prepare_face_qa.py', 'check_face_qa.h', 'face_qa.py',
    'wardrobe_qa.py', 'test_wardrobe_qa.py', 'check_wardrobe_qa.h', 'tests/wardrobe_qa_priority.json', 'tests/wardrobe_qa_risk.json', 'docs/WARDROBE_AUDIT.csv', 'docs/WARDROBE_PRIORITY.csv',
    'wardrobe_material_audit.py', 'test_wardrobe_material_audit.py', 'docs/WARDROBE_MATERIAL_AUDIT.md',
    'compile_vest_consensus.py', 'test_vest_consensus.py', 'docs/WORK_IN_PROGRESS.md',
    'check_character3d.cpp', 'local_character_pose.h', 'check_local_character_pose.h', 'check_character_atlas.h', 'check_character_renderer.h', 'check_character_clothing_profile.h', 'check_character_backpack.h', 'check_character_hair.h',
    'test_hair_coffeehouse.py', 'test_hair_coffeehouse.cpp', 'character_hair_compact.h', 'character_hair_compact_catalog.h',
    'generate_hair_compact_catalog.py', 'test_hair_compact.cpp', 'hair_seam_qa.py', 'prepare_hair_seam_qa.py', 'check_hair_seam_qa.h', 'prepare_hair_seam_guard_qa.py', 'hair_profile_qa.py', 'docs/HAIR_SEAM_QA.md', 'test_character_layers.py',
    'preview_character3d.py', 'docs/CHARACTER_3D.md', 'docs/BACKPACK_QA.md', 'docs/character-turnaround.png',
    'tests/character_fixture.dm', 'create_character_fixture.py',
    'test_local_pose_cpu.cpp', 'docs/FIRST_PERSON_PLAYTEST.md',
    'folder_meshes.py', 'preview_folders.py', 'folder_frames.h', 'test_folder_meshes.py', 'test_folder_scene.cpp',
    'beaker_lid_frames.h', 'test_beaker_lid_frames.py', 'docs/BEAKER_LID_QA.md',
    'additional_models.py', 'portable_item_meshes.py', 'equipment_meshes.py',
    'power_cell_meshes.py', 'test_power_cell_meshes.py', 'preview_power_cells.py', 'prepare_environment_qa.py', 'check_environment_qa.h',
    'wooden_barricade_meshes.py', 'test_wooden_barricade_meshes.py',
    'vent_meshes.py', 'test_vent_meshes.py', 'vent_composite_hints.py', 'test_vent_composite_hints.py', 'vent_plan_frames.h', 'decorative_stairs.h', 'test_decorative_stairs.cpp',
    'extinguisher_cabinet_meshes.py', 'test_extinguisher_cabinet_meshes.py',
    'consumable_meshes.py', 'utility_meshes.py', 'test_utility_meshes.py', 'test_equipment_meshes.py',
    'inventory_world_objects.py', 'verify_object_roster.py', 'test_object_inventory.py', 'tests/world_object_roster.json',
    'test_additional_model_audit.py', 'docs/ENVIRONMENT_QA.md', 'docs/MODEL_BACKLOG.md', 'docs/CHARACTER_COVERAGE.md',
    'preview_consumables.py', 'prepare_portable_qa.py', 'docs/VISUAL_QA.md', 'docs/MODEL_COVERAGE.csv',
)


def export_source(output: Path) -> dict[str, str]:
    output = output.resolve()
    # Refuse existing destinations, including symlinks. No deletion or git action.
    if output.exists() or output.is_symlink():
        raise FileExistsError(f'Refusing to overwrite {output}; choose a new directory')
    sources = [(name, ROOT / name) for name in SOURCE_FILES]
    for _, source in sources:
        if not source.is_file() or source.is_symlink():
            raise ValueError(f'Missing or symlinked source file: {source}')
    output.mkdir(parents=True, exist_ok=False)
    manifest = {}
    for name, source in sources:
        target = output / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        manifest[name] = hashlib.sha256(target.read_bytes()).hexdigest()
    (output / 'SOURCE_MANIFEST.json').write_text(
        json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    return manifest


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'publish/ss13-first-person')
    args = parser.parse_args()
    manifest = export_source(args.output)
    print(f'Exported {len(manifest)} source files to {args.output.resolve()}')
    print('No Git repository was created and nothing was uploaded.')


if __name__ == '__main__':
    main()
