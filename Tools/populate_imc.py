"""Populate /Game/ShiftStore/Input/IMC_Gameplay with the project's input mappings.

Run inside the UE editor:
  Tools -> Execute Python Script... -> select this file

Then restart PIE (or the editor) so the mapping context is re-applied.
"""
import unreal

IMC_PATH = "/Game/ShiftStore/Input/IMC_Gameplay"
INPUT_ROOT = "/Game/ShiftStore/Input"


def load_asset(path):
    asset = unreal.load_asset(path)
    if not asset:
        raise RuntimeError(f"Missing asset: {path}")
    return asset


def make_key(name):
    key = unreal.Key()
    key.import_text(name)
    return key


def swizzle_yxz():
    mod = unreal.InputModifierSwizzleAxis()
    mod.set_editor_property("order", unreal.InputAxisSwizzle.YXZ)
    return mod


def negate(x=False, y=False, z=False):
    mod = unreal.InputModifierNegate()
    mod.set_editor_property("x", x)
    mod.set_editor_property("y", y)
    mod.set_editor_property("z", z)
    return mod


def add_mapping(imc, action, key_name, modifiers=()):
    mapping = imc.map_key(action, make_key(key_name))
    for modifier in modifiers:
        mapping.modifiers.append(modifier)
    return mapping


def main():
    imc = load_asset(IMC_PATH)

    actions = {
        "Move": load_asset(f"{INPUT_ROOT}/IA_Move"),
        "LookMouse": load_asset(f"{INPUT_ROOT}/IA_LookMouse"),
        "LookGamepad": load_asset(f"{INPUT_ROOT}/IA_LookGamepad"),
        "Interact": load_asset(f"{INPUT_ROOT}/IA_Interact"),
        "Throw": load_asset(f"{INPUT_ROOT}/IA_Throw"),
        "Drop": load_asset(f"{INPUT_ROOT}/IA_Drop"),
        "Task": load_asset(f"{INPUT_ROOT}/IA_Task"),
        "Sprint": load_asset(f"{INPUT_ROOT}/IA_Sprint"),
        "Pause": load_asset(f"{INPUT_ROOT}/IA_Pause"),
        "Rules": load_asset(f"{INPUT_ROOT}/IA_Rules"),
    }

    # Make the operation idempotent.
    imc.unmap_all()

    # IA_Move: keyboard is 1D, so swizzle X -> Y and negate as needed.
    add_mapping(imc, actions["Move"], "W", [swizzle_yxz()])
    add_mapping(imc, actions["Move"], "S", [swizzle_yxz(), negate(y=True)])
    add_mapping(imc, actions["Move"], "A", [negate(x=True)])
    add_mapping(imc, actions["Move"], "D")
    add_mapping(imc, actions["Move"], "Gamepad_Left2D")

    add_mapping(imc, actions["LookMouse"], "Mouse2D")
    add_mapping(imc, actions["LookGamepad"], "Gamepad_Right2D")

    add_mapping(imc, actions["Interact"], "E")
    add_mapping(imc, actions["Interact"], "LeftMouseButton")
    add_mapping(imc, actions["Interact"], "Gamepad_FaceButton_Bottom")

    add_mapping(imc, actions["Throw"], "F")
    add_mapping(imc, actions["Throw"], "RightMouseButton")
    add_mapping(imc, actions["Throw"], "Q")
    add_mapping(imc, actions["Throw"], "Gamepad_RightTrigger")

    add_mapping(imc, actions["Drop"], "G")
    add_mapping(imc, actions["Drop"], "Gamepad_DPad_Down")

    add_mapping(imc, actions["Task"], "Tab")
    add_mapping(imc, actions["Task"], "Gamepad_LeftShoulder")

    add_mapping(imc, actions["Sprint"], "LeftShift")
    add_mapping(imc, actions["Sprint"], "Gamepad_LeftThumbstick")

    add_mapping(imc, actions["Pause"], "Escape")
    add_mapping(imc, actions["Pause"], "Gamepad_Special_Right")

    add_mapping(imc, actions["Rules"], "R")
    add_mapping(imc, actions["Rules"], "Gamepad_Special_Left")

    # Ensure pause can close with the same input while the world is paused.
    actions["Pause"].set_editor_property("trigger_when_paused", True)

    unreal.EditorAssetLibrary.save_loaded_asset(imc, only_if_is_dirty=False)
    for action in actions.values():
        unreal.EditorAssetLibrary.save_loaded_asset(action, only_if_is_dirty=False)

    mapping_data = imc.get_editor_property("default_key_mappings")
    mappings = mapping_data.get_editor_property("mappings")
    unreal.log(f"IMC_Gameplay now has {len(mappings)} mappings")


if __name__ == "__main__":
    main()
