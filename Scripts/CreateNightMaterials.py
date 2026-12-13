"""Run once in the UE editor with -run=pythonscript -script=... to rebuild the night materials."""
import unreal as ue

lib = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()


def create(name, cls, factory, folder="/Game/Homework3"):
    path = folder + "/" + name
    if assets.does_asset_exist(path):
        return assets.load_asset(path)
    return tools.create_asset(name, folder, cls, factory())


def node(kind, x, y, **props):
    expr = lib.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
    for key, value in props.items():
        expr.set_editor_property(key, value)
    return expr


def connect(source, target, pin=""):
    if not lib.connect_material_expressions(source, "", target, pin):
        raise RuntimeError(f"Bad connection {source} -> {target} {pin}")


def op(kind, x, y, a, b):
    expr = node(kind, x, y)
    connect(a, expr, "A")
    connect(b, expr, "B")
    return expr


def output(expr, prop):
    if not lib.connect_material_property(expr, "", getattr(ue.MaterialProperty, "MP_" + prop)):
        raise RuntimeError(prop)


def material(name, translucent=False):
    m = create(name, ue.Material, ue.MaterialFactoryNew)
    lib.delete_all_material_expressions(m)
    m.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    if translucent:
        m.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
        m.set_editor_property("used_with_skeletal_mesh", True)
    return m


def save():
    lib.recompile_material(mat)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError(mat.get_name())


mat = material("M_Ember")
color = node("VectorParameter", -610, 0, parameter_name="FireColor", default_value=ue.LinearColor(1, .24, .025, 1))
glow = node("ScalarParameter", -610, 220, parameter_name="Glow", default_value=9.)
output(op("Multiply", -260, 0, color, glow), "EMISSIVE_COLOR")
save()

mat = material("M_Ghost", True)
rim = node("Fresnel", -1350, -180, exponent=2.2, base_reflect_fraction=.22)
cold = node("Constant3Vector", -1350, -690, constant=ue.LinearColor(.12, 1.65, 3.4, 1))
hot = node("Constant3Vector", -1350, -490, constant=ue.LinearColor(5., .28, .04, 1))
damage = node("ScalarParameter", -1350, -330, parameter_name="Damage", default_value=0.)
tint = op("LinearInterpolate", -980, -540, cold, hot)
connect(damage, tint, "Alpha")
output(op("Multiply", -480, -330, tint, rim), "EMISSIVE_COLOR")

# Keep the threshold fixed on the ghost's surface as it moves.
pos = node("WorldPosition", -1900, 360)
origin = node("ObjectPositionWS", -1900, 550)
local = op("Subtract", -1610, 360, pos, origin)
noise = node("Noise", -1350, 360, scale=.072, levels=3, output_min=0., output_max=1.)
connect(local, noise)
fade = node("ScalarParameter", -1340, 640, parameter_name="Dissolve", default_value=-.1)
cut = op("Subtract", -1040, 380, noise, fade)
sharp = node("Multiply", -810, 380, const_b=16.)
connect(cut, sharp, "A")
mask = node("Saturate", -580, 380)
connect(sharp, mask)
body = node("Add", -850, 30, const_b=.28)
connect(rim, body, "A")
output(op("Multiply", -270, 160, body, mask), "OPACITY")
save()
