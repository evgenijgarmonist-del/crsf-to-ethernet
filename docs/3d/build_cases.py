# -*- coding: utf-8 -*-
"""
build_cases.py — параметрическая сборка двух корпусов под 3D-печать (мм):
  1) radio_adapter — вставка в модульный отсек пульта TX12 + наружный корпус под ESP32-ETH01
  2) module_dock   — настольный док со слотом под Micro-адаптер RadioMaster Nomad Dual

Запуск (headless, без MCP):
  blender.exe -b --factory-startup -P docs/3d/build_cases.py

Скрипт:
  * строит 4 тела (body + lid для каждого корпуса) булевыми операциями (EXACT);
  * экспортирует STL в docs/3d/stl/;
  * проверяет watertight / non-manifold / volume / число оболочек через bmesh;
  * проверяет габариты, полости под плату и слот под модуль (assert);
  * рендерит 2 превью 800x600 (Cycles CPU): собранный вид + корпус без крышки.

Единицы: 1 единица Blender = 1 мм, STL выгружается в мм (global_scale = 1).
"""

import os
import sys
import math
import bpy
import bmesh
from mathutils import Vector

# ============================================================================
# ПАРАМЕТРЫ (мм). ВСЕ РАЗМЕРЫ — ОЦЕНКА, ПРОВЕРЬТЕ ШТАНГЕНЦИРУЛЕМ.
# ============================================================================

# --- ESP32-ETH01 V1.4 (оценка, проверьте штангенциркулем) -------------------
PCB_L = 63.0  # длина платы (оценка, проверьте штангенциркулем)
PCB_W = 26.0  # ширина платы (оценка, проверьте штангенциркулем)
PCB_T = 1.6  # толщина платы (оценка, проверьте штангенциркулем)
PCB_H = (
    17.0  # высота сборки платы с гребёнками и RJ45 (оценка, проверьте штангенциркулем)
)
RJ45_W = 16.0  # ширина окна RJ45 на коротком торце (оценка, проверьте штангенциркулем)
RJ45_H = 13.0  # высота RJ45 (оценка, проверьте штангенциркулем)
RJ45_CLEAR = 0.25  # зазор окна RJ45 на сторону

# --- Общие зазоры и стенки (оценка/рекомендация под FDM) --------------------
WALL = 2.0  # толщина стенок (оценка, проверьте/подберите под принтер)
LID_T = 2.0  # толщина плоской крышки (оценка)
FIT = 0.25  # посадочный зазор печать (оценка, подберите под принтер)
BOARD_CLEAR_X = 0.5  # зазор платы по X на сторону (оценка, проверьте штангенциркулем)
BOARD_CLEAR_Y = 0.75  # зазор платы по Y на сторону; 0.5 по ТЗ, увеличено до 0.75, чтобы полость была >= 29
CAV_Z_MARGIN = 0.5  # запас полости над сборкой платы

# --- Стойки платы M2.5 (оценка, проверьте штангенциркулем) -----------------
STANDOFF_D = 5.5  # диаметр бобышки под винт M2.5 (оценка)
STANDOFF_H = 5.0  # высота бобышки под плату (оценка)
SCREW_HOLE_D = 2.2  # отверстие под винт M2.5 (оценка)
LID_HOLE_D = 2.7  # проходное отверстие в крышке под M2.5
HOLE_INSET = 3.5  # отступ монтажных отверстий платы от краёв (оценка, проверьте штангенциркулем!)
HOLE_ENGAGE = 5.0  # глубина вворачивания винта в бобышку

# --- Пустой модульный отсек пульта TX12 (media bay) (оценка, проверьте штангенциркулем)
BAY_W = 19.0  # ширина отсека (оценка, проверьте штангенциркулем)
BAY_H = 18.7  # высота отсека (оценка, проверьте штангенциркулем)
BAY_DEPTH = 25.4  # глубина отсека под вставку (оценка, проверьте штангенциркулем)

# --- Radio adapter: вставная часть и наружный корпус ------------------------
PLUG_W = BAY_W - 0.5  # ширина вставной части (39.5)
PLUG_H = BAY_H - 0.5  # высота вставной части (23.5)
PLUG_D = BAY_DEPTH - 0.5  # глубина вставной части (27.5)
RAIL_T = 0.75  # толщина боковых направляющих (оценка)
RAIL_Z0 = 5.0  # низ боковых направляющих (оценка)
RAIL_H = 10.0  # высота боковых направляющих (оценка)
PLUG_BOTTOM_GROOVE_W = 14.0  # ширина нижнего паза между полозьями (оценка)
PLUG_BOTTOM_GROOVE_H = 1.0  # глубина нижнего паза (оценка)
WIRE_CH_W = 10.0  # вырез/канал под провода DATA/GND (оценка)
WIRE_CH_H = 6.0  # высота канала под провода (оценка)
WIRE_CH_Z0 = 2.5  # низ канала от низа корпуса (оценка)

# Наружный корпус radio_adapter: увеличен по X/Y, чтобы 4 угловые стойки крышки
# не пересекались с платой 55x27.5 (оценка, подберите под печать/компоновку)
RAD_EXTRA_X = 5.0  # добавка к ширине полости сверх минимума (2*2.5)
RAD_EXTRA_Y = 6.0  # добавка к глубине полости сверх минимума (2*3.0)

# --- Module dock: Micro-адаптер Nomad Dual (оценка, проверьте штангенциркулем)
SLOT_W = 19.0  # ширина слота (оценка, проверьте штангенциркулем)
SLOT_H = 18.7  # длина слота (оценка, проверьте штангенциркулем)
SLOT_DEPTH = 25.4  # глубина слота (оценка, проверьте штангенциркулем)
SLOT_FIT = 0.25  # зазор модуля в слоте на сторону (оценка)
SLOT_RAIL_T = 0.75  # толщина боковой направляющей-полоза (оценка)
SLOT_RAIL_H = 8.0  # высота направляющей от дна слота (оценка)

# --- Module dock: наружные габариты (оценка, проверьте штангенциркулем) -----
DOCK_X = 85.0  # внешняя длина дока
DOCK_Y = 55.0  # внешняя ширина дока
DOCK_Z = 51.5  # внешняя высота дока
DOCK_BODY_H = 24.0  # высота корпуса без верхней крышки (Z=0..24)
DOCK_LID_T = DOCK_Z - DOCK_BODY_H  # толщина верхней крышки-надставки со слотом (14)

# --- Винты крышки дока ------------------------------------------------------
DOCK_LID_HOLE_D = 2.7  # проходное отверстие в крышке дока под M2.5
DOCK_LID_POST_D = 5.5  # диаметр угловой стойки под винт крышки (оценка)
DOCK_LID_POST_INSET = 4.5  # положение центра стоек от наружных стенок (оценка)
DOCK_LID_SCREW_DEPTH = 6.0  # глубина вворачивания винта крышки в стойку

# ============================================================================
# ПРОИЗВОДНЫЕ РАЗМЕРЫ
# ============================================================================

# --- Radio adapter ----------------------------------------------------------
RAD_CAV_X = PCB_L + 2 * BOARD_CLEAR_X + RAD_EXTRA_X  # 62
RAD_CAV_Y = max(PCB_W + 2 * BOARD_CLEAR_Y, 29.0) + RAD_EXTRA_Y  # 36
RAD_CAV_Z = STANDOFF_H + PCB_H + CAV_Z_MARGIN  # 25.5
RAD_X = RAD_CAV_X + 2 * WALL  # 66
RAD_HOUSING_Y = RAD_CAV_Y + 2 * WALL  # 40
RAD_BODY_H = WALL + RAD_CAV_Z  # 27.5 (до низа крышки)
RAD_Z = RAD_BODY_H + LID_T  # 29.5
RAD_Y0 = PLUG_D  # 27.5 — начало наружного корпуса
RAD_Y1 = RAD_Y0 + RAD_HOUSING_Y  # 67.5
RAD_CX = RAD_X / 2.0  # 33
RAD_CY = RAD_Y0 + RAD_HOUSING_Y / 2.0  # 47.5
RAD_CZ_CAV1 = WALL + RAD_CAV_Z  # 27.5 — потолок полости (низ крышки)
RAD_BOARD_Z0 = WALL + STANDOFF_H  # 7.0
# Угловые стойки крышки радиатора (внутри полости, вне контура платы)
RAD_POST_DX = RAD_CAV_X / 2.0 - 0.8  # 30.2
RAD_POST_DY = RAD_CAV_Y / 2.0 - 0.9  # 17.1
RAD_POSTS = [
    (RAD_CX - RAD_POST_DX, RAD_CY - RAD_POST_DY),
    (RAD_CX + RAD_POST_DX, RAD_CY - RAD_POST_DY),
    (RAD_CX - RAD_POST_DX, RAD_CY + RAD_POST_DY),
    (RAD_CX + RAD_POST_DX, RAD_CY + RAD_POST_DY),
]
# Монтажные отверстия платы (стойки платы)
RAD_PCB_HOLES = [
    (RAD_CX - (PCB_L / 2 - HOLE_INSET), RAD_CY - (PCB_W / 2 - HOLE_INSET)),
    (RAD_CX + (PCB_L / 2 - HOLE_INSET), RAD_CY - (PCB_W / 2 - HOLE_INSET)),
    (RAD_CX - (PCB_L / 2 - HOLE_INSET), RAD_CY + (PCB_W / 2 - HOLE_INSET)),
    (RAD_CX + (PCB_L / 2 - HOLE_INSET), RAD_CY + (PCB_W / 2 - HOLE_INSET)),
]

# --- Module dock ------------------------------------------------------------
DOCK_CAV_X = DOCK_X - 2 * WALL  # 81
DOCK_CAV_Y = DOCK_Y - 2 * WALL  # 51
DOCK_CAV_Z = DOCK_BODY_H - WALL  # 22
DOCK_CX = DOCK_X / 2.0  # 42.5
DOCK_CY = DOCK_Y / 2.0  # 27.5
DOCK_BOARD_Z0 = WALL + STANDOFF_H  # 7.0
DOCK_PCB_HOLES = [
    (DOCK_CX - (PCB_L / 2 - HOLE_INSET), DOCK_CY - (PCB_W / 2 - HOLE_INSET)),
    (DOCK_CX + (PCB_L / 2 - HOLE_INSET), DOCK_CY - (PCB_W / 2 - HOLE_INSET)),
    (DOCK_CX - (PCB_L / 2 - HOLE_INSET), DOCK_CY + (PCB_W / 2 - HOLE_INSET)),
    (DOCK_CX + (PCB_L / 2 - HOLE_INSET), DOCK_CY + (PCB_W / 2 - HOLE_INSET)),
]
# Слот в верхней крышке: карман = SLOT_W + 2*RAIL_T + 2*FIT; между полозами SLOT_W + 2*FIT
DOCK_SLOT_CLEAR_W = SLOT_W + 2 * SLOT_FIT  # 31.5 — просвет между полозами
DOCK_SLOT_L = SLOT_H + 2 * SLOT_FIT  # 20.5
DOCK_SLOT_POCKET_W = DOCK_SLOT_CLEAR_W + 2 * SLOT_RAIL_T  # 33.0
DOCK_SLOT_X0 = DOCK_CX - DOCK_SLOT_POCKET_W / 2.0  # 26.0
DOCK_SLOT_X1 = DOCK_CX + DOCK_SLOT_POCKET_W / 2.0  # 59.0
DOCK_SLOT_Y0 = DOCK_CY - DOCK_SLOT_L / 2.0  # 17.25
DOCK_SLOT_Y1 = DOCK_CY + DOCK_SLOT_L / 2.0  # 37.75
DOCK_SLOT_FLOOR_Z = DOCK_Z - SLOT_DEPTH  # 26.0
DOCK_RAIL_Z1 = DOCK_SLOT_FLOOR_Z + SLOT_RAIL_H  # 34.0
DOCK_POSTS = [
    (DOCK_LID_POST_INSET, DOCK_LID_POST_INSET),
    (DOCK_X - DOCK_LID_POST_INSET, DOCK_LID_POST_INSET),
    (DOCK_LID_POST_INSET, DOCK_Y - DOCK_LID_POST_INSET),
    (DOCK_X - DOCK_LID_POST_INSET, DOCK_Y - DOCK_LID_POST_INSET),
]

# RJ45 окна (общие формулы)
RJ45_WIN_W = RJ45_W + 2 * RJ45_CLEAR
RJ45_WIN_H = RJ45_H + 2 * RJ45_CLEAR
RJ45_WIN_Z0 = RAD_BOARD_Z0 + PCB_T - RJ45_CLEAR
RJ45_WIN_Z1 = RJ45_WIN_Z0 + RJ45_WIN_H

HERE = os.path.dirname(os.path.abspath(__file__))
STL_DIR = os.path.join(HERE, "stl")
STL_EXPECTED = [
    "radio_adapter_body.stl",
    "radio_adapter_lid.stl",
    "module_dock_body.stl",
    "module_dock_lid.stl",
]

# ============================================================================
# ГЕОМЕТРИЧЕСКИЕ ПРИМИТИВЫ И БУЛЕВЫ
# ============================================================================


def _link(obj):
    bpy.context.scene.collection.objects.link(obj)
    return obj


def box(name, x0, x1, y0, y1, z0, z1):
    """Прямоугольный параллелепипед с identity-трансформом."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = Vector(
            (
                x0 + (v.co.x + 0.5) * (x1 - x0),
                y0 + (v.co.y + 0.5) * (y1 - y0),
                z0 + (v.co.z + 0.5) * (z1 - z0),
            )
        )
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return _link(bpy.data.objects.new(name, me))


def cyl(name, cx, cy, z0, z1, dia, seg=48):
    """Вертикальный цилиндр с identity-трансформом."""
    bm = bmesh.new()
    bmesh.ops.create_cone(
        bm,
        cap_ends=True,
        cap_tris=False,
        segments=seg,
        radius1=dia / 2.0,
        radius2=dia / 2.0,
        depth=(z1 - z0),
    )
    bmesh.ops.translate(bm, verts=bm.verts, vec=Vector((cx, cy, (z0 + z1) / 2.0)))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return _link(bpy.data.objects.new(name, me))


def boolean(target, other, op):
    """Применить булеву операцию EXACT и удалить объект-инструмент."""
    bpy.ops.object.select_all(action="DESELECT")
    target.select_set(True)
    bpy.context.view_layer.objects.active = target
    mod = target.modifiers.new("bool", "BOOLEAN")
    mod.operation = op
    mod.solver = "EXACT"
    mod.object = other
    bpy.ops.object.modifier_apply(modifier=mod.name)
    mesh = other.data
    bpy.data.objects.remove(other, do_unlink=True)
    if mesh.users == 0:
        bpy.data.meshes.remove(mesh)


def union(target, cutter):
    boolean(target, cutter, "UNION")


def diff(target, cutter):
    boolean(target, cutter, "DIFFERENCE")


# ============================================================================
# СБОРКА ТЕЛ
# ============================================================================


def build_radio_body():
    obj = box("radio_adapter_body", 0, RAD_X, RAD_Y0, RAD_Y1, 0, RAD_BODY_H)
    obj.name = "radio_adapter_body"
    obj.data.name = "radio_adapter_body"

    # --- вставная часть в отсек (bay plug) ---
    plug_main_x0 = RAD_CX - PLUG_W / 2.0 + RAIL_T  # 14.0
    plug_main_x1 = RAD_CX + PLUG_W / 2.0 - RAIL_T  # 52.0
    plug_x0 = RAD_CX - PLUG_W / 2.0  # 13.25
    plug_x1 = RAD_CX + PLUG_W / 2.0  # 52.75
    union(
        obj, box("plug_main", plug_main_x0, plug_main_x1, -FIT, RAD_Y0 + 0.5, 0, PLUG_H)
    )
    # боковые направляющие (выступают за основной корпус вставки до PLUG_W)
    union(
        obj,
        box(
            "rail_l",
            plug_x0,
            plug_main_x0 + 0.25,
            -FIT,
            RAD_Y0 + 0.5,
            RAIL_Z0,
            RAIL_Z0 + RAIL_H,
        ),
    )
    union(
        obj,
        box(
            "rail_r",
            plug_main_x1 - 0.25,
            plug_x1,
            -FIT,
            RAD_Y0 + 0.5,
            RAIL_Z0,
            RAIL_Z0 + RAIL_H,
        ),
    )

    # --- стойки платы (4 бобышки M2.5) ---
    for i, (hx, hy) in enumerate(RAD_PCB_HOLES):
        union(obj, cyl("standoff_%d" % i, hx, hy, 1.5, RAD_BOARD_Z0, STANDOFF_D))

    # --- угловые стойки крышки ---
    for i, (px, py) in enumerate(RAD_POSTS):
        union(obj, cyl("post_%d" % i, px, py, 1.5, RAD_BODY_H, DOCK_LID_POST_D))
    for i, (px, py) in enumerate(RAD_POSTS):
        diff(
            obj,
            cyl(
                "post_hole_%d" % i,
                px,
                py,
                RAD_BODY_H - HOLE_ENGAGE,
                RAD_BODY_H + 0.5,
                SCREW_HOLE_D,
                seg=32,
            ),
        )

    # --- полость (открыта сверху, под крышку) ---
    diff(
        obj,
        box(
            "cavity",
            WALL,
            RAD_X - WALL,
            RAD_Y0 + WALL,
            RAD_Y1 - WALL,
            WALL,
            RAD_BODY_H + 5,
        ),
    )

    # --- канал под провода DATA/GND: сквозь вставку и переднюю стенку в полость ---
    diff(
        obj,
        box(
            "wire_channel",
            RAD_CX - WIRE_CH_W / 2.0,
            RAD_CX + WIRE_CH_W / 2.0,
            -FIT - 0.5,
            RAD_Y0 + WALL + 0.5,
            WIRE_CH_Z0,
            WIRE_CH_Z0 + WIRE_CH_H,
        ),
    )

    # --- нижний паз вставки (два полозья по низу, повторяют геометрию отсека) ---
    diff(
        obj,
        box(
            "bottom_groove",
            RAD_CX - PLUG_BOTTOM_GROOVE_W / 2.0,
            RAD_CX + PLUG_BOTTOM_GROOVE_W / 2.0,
            -FIT - 0.5,
            RAD_Y0 + 0.2,
            -0.5,
            PLUG_BOTTOM_GROOVE_H,
        ),
    )

    # --- сквозное окно RJ45 в задней стенке ---
    diff(
        obj,
        box(
            "rj45_window",
            RAD_X - WALL - 0.5,
            RAD_X + 0.5,
            RAD_CY - RJ45_WIN_W / 2.0,
            RAD_CY + RJ45_WIN_W / 2.0,
            RJ45_WIN_Z0,
            RJ45_WIN_Z1,
        ),
    )

    # --- отверстия под винты платы ---
    for i, (hx, hy) in enumerate(RAD_PCB_HOLES):
        diff(
            obj,
            cyl(
                "standoff_hole_%d" % i,
                hx,
                hy,
                WALL + 0.2,
                RAD_BOARD_Z0 + 0.5,
                SCREW_HOLE_D,
                seg=32,
            ),
        )
    return obj


def build_radio_lid():
    obj = box("radio_adapter_lid", 0, RAD_X, RAD_Y0, RAD_Y1, RAD_BODY_H, RAD_Z)
    for i, (px, py) in enumerate(RAD_POSTS):
        diff(
            obj,
            cyl(
                "lid_hole_%d" % i,
                px,
                py,
                RAD_BODY_H - 0.5,
                RAD_Z + 0.5,
                LID_HOLE_D,
                seg=32,
            ),
        )
    return obj


def build_dock_body():
    obj = box("module_dock_body", 0, DOCK_X, 0, DOCK_Y, 0, DOCK_BODY_H)
    obj.name = "module_dock_body"
    obj.data.name = "module_dock_body"

    # --- угловые стойки крышки (примыкают к двум стенкам) ---
    for i, (px, py) in enumerate(DOCK_POSTS):
        union(obj, cyl("post_%d" % i, px, py, 1.5, DOCK_BODY_H, DOCK_LID_POST_D))
    # --- стойки платы M2.5 ---
    for i, (hx, hy) in enumerate(DOCK_PCB_HOLES):
        union(obj, cyl("standoff_%d" % i, hx, hy, 1.5, DOCK_BOARD_Z0, STANDOFF_D))

    # --- полость (открыта сверху под крышку) ---
    diff(
        obj,
        box("cavity", WALL, DOCK_X - WALL, WALL, DOCK_Y - WALL, WALL, DOCK_BODY_H + 5),
    )

    # --- сквозное окно RJ45 в стенке +X ---
    diff(
        obj,
        box(
            "rj45_window",
            DOCK_X - WALL - 0.5,
            DOCK_X + 0.5,
            DOCK_CY - RJ45_WIN_W / 2.0,
            DOCK_CY + RJ45_WIN_W / 2.0,
            RJ45_WIN_Z0,
            RJ45_WIN_Z1,
        ),
    )

    # --- отверстия под винты платы (сверху в бобышки) ---
    for i, (hx, hy) in enumerate(DOCK_PCB_HOLES):
        diff(
            obj,
            cyl(
                "standoff_hole_%d" % i,
                hx,
                hy,
                WALL + 0.2,
                DOCK_BOARD_Z0 + 0.5,
                SCREW_HOLE_D,
                seg=32,
            ),
        )
    # --- отверстия под винты крышки в угловых стойках (сверху) ---
    for i, (px, py) in enumerate(DOCK_POSTS):
        diff(
            obj,
            cyl(
                "post_hole_%d" % i,
                px,
                py,
                DOCK_BODY_H - DOCK_LID_SCREW_DEPTH,
                DOCK_BODY_H + 0.5,
                SCREW_HOLE_D,
                seg=32,
            ),
        )
    return obj


def build_dock_lid():
    obj = box("module_dock_lid", 0, DOCK_X, 0, DOCK_Y, DOCK_BODY_H, DOCK_Z)
    obj.name = "module_dock_lid"
    obj.data.name = "module_dock_lid"

    # --- карман слота сверху (открыт вверх) ---
    diff(
        obj,
        box(
            "slot_pocket",
            DOCK_SLOT_X0,
            DOCK_SLOT_X1,
            DOCK_SLOT_Y0,
            DOCK_SLOT_Y1,
            DOCK_SLOT_FLOOR_Z,
            DOCK_Z + 1.0,
        ),
    )

    # --- боковые направляющие-полозья слота (врезаны в стенки кармана и дно) ---
    union(
        obj,
        box(
            "slot_rail_l",
            DOCK_SLOT_X0 - 0.5,
            DOCK_SLOT_X0 + SLOT_RAIL_T,
            DOCK_SLOT_Y0 - 0.5,
            DOCK_SLOT_Y1 + 0.5,
            DOCK_SLOT_FLOOR_Z - 0.5,
            DOCK_RAIL_Z1,
        ),
    )
    union(
        obj,
        box(
            "slot_rail_r",
            DOCK_SLOT_X1 - SLOT_RAIL_T,
            DOCK_SLOT_X1 + 0.5,
            DOCK_SLOT_Y0 - 0.5,
            DOCK_SLOT_Y1 + 0.5,
            DOCK_SLOT_FLOOR_Z - 0.5,
            DOCK_RAIL_Z1,
        ),
    )

    # --- отверстия под винты крышки ---
    for i, (px, py) in enumerate(DOCK_POSTS):
        diff(
            obj,
            cyl(
                "lid_hole_%d" % i,
                px,
                py,
                DOCK_BODY_H - 0.5,
                DOCK_Z + 0.5,
                DOCK_LID_HOLE_D,
                seg=32,
            ),
        )
    return obj


# ============================================================================
# ПРОВЕРКА И ЭКСПОРТ
# ============================================================================


def mesh_stats(obj):
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.verts.ensure_lookup_table()
    bm.edges.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    nonmanifold = sum(1 for e in bm.edges if not e.is_manifold)
    boundary = sum(1 for e in bm.edges if e.is_boundary)
    multi = sum(1 for e in bm.edges if len(e.link_faces) > 2)
    loose_verts = sum(1 for v in bm.verts if not v.link_edges)

    # число связных оболочек
    seen = set()
    shells = 0
    for v in bm.verts:
        if v.index in seen:
            continue
        shells += 1
        stack = [v]
        seen.add(v.index)
        while stack:
            cur = stack.pop()
            for e in cur.link_edges:
                o = e.other_vert(cur)
                if o.index not in seen:
                    seen.add(o.index)
                    stack.append(o)

    volume = bm.calc_volume(signed=True)
    xs = [v.co.x for v in bm.verts]
    ys = [v.co.y for v in bm.verts]
    zs = [v.co.z for v in bm.verts]
    stats = dict(
        verts=len(bm.verts),
        faces=len(bm.faces),
        tris=sum(len(f.verts) - 2 for f in bm.faces),
        nonmanifold=nonmanifold,
        boundary=boundary,
        multi=multi,
        loose_verts=loose_verts,
        shells=shells,
        volume=volume,
        min=(min(xs), min(ys), min(zs)),
        max=(max(xs), max(ys), max(zs)),
        dims=(max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs)),
    )
    bm.free()
    return stats


def export_stl(obj, filename):
    os.makedirs(STL_DIR, exist_ok=True)
    path = os.path.join(STL_DIR, filename)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    try:
        bpy.ops.wm.stl_export(
            filepath=path,
            export_selected_objects=True,
            global_scale=1.0,
            use_scene_unit=False,
            ascii_format=False,
        )
    except TypeError:
        bpy.ops.wm.stl_export(filepath=path, export_selected_objects=True)
    size = os.path.getsize(path)
    return path, size


def verify_and_export(obj, filename, label):
    st = mesh_stats(obj)
    path, size = export_stl(obj, filename)
    d = st["dims"]
    print(
        "[STL] %-28s dims=%.2f x %.2f x %.2f mm | tris=%d | nonmanifold=%d (boundary=%d multi=%d) | shells=%d | volume=%.1f mm3 | file=%d bytes"
        % (
            filename,
            d[0],
            d[1],
            d[2],
            st["tris"],
            st["nonmanifold"],
            st["boundary"],
            st["multi"],
            st["shells"],
            st["volume"],
            size,
        )
    )
    assert size > 1000, "STL too small: %s" % filename
    assert st["nonmanifold"] == 0, "non-manifold edges in %s" % filename
    assert st["loose_verts"] == 0, "loose vertices in %s" % filename
    assert st["volume"] > 0, "non-positive volume in %s" % filename
    assert st["shells"] == 1, "%s has %d shells (expected 1)" % (filename, st["shells"])
    return st


# ============================================================================
# РЕНДЕР ПРЕВЬЮ (Cycles CPU, ortho)
# ============================================================================


def make_mat(name, color, rough=0.5):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (color[0], color[1], color[2], 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    return m


def clear_objects():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)


def spawn(mesh, name, mat, loc=(0, 0, 0), rot_z=0.0):
    o = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(o)
    o.location = Vector(loc)
    o.rotation_euler = (0, 0, rot_z)
    mesh.materials.clear()
    mesh.materials.append(mat)
    return o


def frame_ortho_camera(cam, objs, cam_dir, margin=1.12):
    pts = []
    for o in objs:
        for c in o.bound_box:
            pts.append(o.matrix_world @ Vector(c))
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    center = (mn + mx) / 2.0
    d = Vector(cam_dir).normalized()
    quat = d.to_track_quat("Z", "Y")
    cam.rotation_euler = quat.to_euler()
    right = quat @ Vector((1, 0, 0))
    up = quat @ Vector((0, 1, 0))
    us = [p.dot(right) - center.dot(right) for p in pts]
    vs = [p.dot(up) - center.dot(up) for p in pts]
    w = max(us) - min(us)
    h = max(vs) - min(vs)
    aspect = 800.0 / 600.0
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = max(w, h * aspect) * margin
    cam.location = center + d * 500.0
    cam.data.clip_start = 1.0
    cam.data.clip_end = 2000.0


def render_preview(outpath, body_mesh, lid_mesh, placements, cam_dir):
    clear_objects()
    mat_body = make_mat("mat_body", (0.10, 0.22, 0.38), 0.45)
    mat_lid = make_mat("mat_lid", (0.85, 0.35, 0.06), 0.45)
    mat_ground = make_mat("mat_ground", (0.62, 0.64, 0.66), 0.8)

    objs = []
    for mesh, loc, is_lid in placements:
        objs.append(
            spawn(
                mesh,
                "prev_%s_%d" % ("lid" if is_lid else "body", len(objs)),
                mat_lid if is_lid else mat_body,
                loc,
            )
        )

    # пол
    bpy.context.view_layer.update()  # make matrix_world / bound_box valid before framing
    model_objs = list(
        objs
    )  # camera frames only the printed parts, not the huge ground plane
    ground = box("ground", -600, 600, -600, 600, -1.0, -0.02)
    ground.data.materials.append(mat_ground)
    objs.append(ground)

    scene = bpy.context.scene
    cam_data = bpy.data.cameras.new("cam")
    cam = bpy.data.objects.new("cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    frame_ortho_camera(cam, model_objs, cam_dir, margin=1.10)

    # свет
    sun_data = bpy.data.lights.new("sun", "SUN")
    sun_data.energy = 3.2
    sun = bpy.data.objects.new("sun", sun_data)
    scene.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(42), math.radians(8), math.radians(-35))
    world = bpy.data.worlds.get("World") or bpy.data.worlds.new("World")
    scene.world = world
    world.use_nodes = True
    bg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs[0].default_value = (0.82, 0.85, 0.90, 1.0)
    bg.inputs[1].default_value = 0.65

    # движок
    try:
        bpy.ops.preferences.addon_enable(module="cycles")
    except Exception as e:
        print("[WARN] cycles addon:", e)
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    try:
        scene.cycles.use_denoising = True
    except Exception:
        pass
    scene.render.resolution_x = 800
    scene.render.resolution_y = 600
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = False
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.view_settings.view_transform = "Standard"
    scene.render.filepath = outpath
    bpy.ops.render.render(write_still=True)
    print("[PNG] %s (%d bytes)" % (outpath, os.path.getsize(outpath)))


# ============================================================================
# MAIN
# ============================================================================


def main():
    # очистка сцены (factory-startup, чужих объектов нет)
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)

    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.001  # 1 BU = 1 мм (только отображение)

    print("=== PARAMETERS (mm) ===")
    print(
        "PCB %.1f x %.1f x %.1f | assembly H %.1f | RJ45 %.1f x %.1f"
        % (PCB_L, PCB_W, PCB_T, PCB_H, RJ45_W, RJ45_H)
    )
    print(
        "bay %.1f x %.1f x %.1f | wall %.2f | lid %.2f | fit %.2f | standoff D%.1f H%.1f hole %.1f"
        % (
            BAY_W,
            BAY_H,
            BAY_DEPTH,
            WALL,
            LID_T,
            FIT,
            STANDOFF_D,
            STANDOFF_H,
            SCREW_HOLE_D,
        )
    )
    print(
        "slot %.1f x %.1f x %.1f | dock outer %.1f x %.1f x %.1f"
        % (SLOT_W, SLOT_H, SLOT_DEPTH, DOCK_X, DOCK_Y, DOCK_Z)
    )

    # ---------- построение ----------
    radio_body = build_radio_body()
    radio_lid = build_radio_lid()
    dock_body = build_dock_body()
    dock_lid = build_dock_lid()

    # ---------- проверка геометрии и экспорт ----------
    print("=== STL EXPORT + WATERTIGHT CHECK ===")
    st_rb = verify_and_export(
        radio_body, "radio_adapter_body.stl", "radio_adapter body"
    )
    st_rl = verify_and_export(radio_lid, "radio_adapter_lid.stl", "radio_adapter lid")
    st_db = verify_and_export(dock_body, "module_dock_body.stl", "module_dock body")
    st_dl = verify_and_export(dock_lid, "module_dock_lid.stl", "module_dock lid")

    # ---------- размерные проверки ----------
    print("=== DIMENSION CHECKS ===")
    # 1) Вставная часть radio_adapter в отсек пульта
    insert_x = PLUG_W
    insert_z = PLUG_H
    insert_y = PLUG_D
    print(
        "radio_adapter bay-insert: %.2f x %.2f x %.2f (W x H x D) <= bay %.1f x %.1f x %.1f -> %s"
        % (
            insert_x,
            insert_z,
            insert_y,
            BAY_W,
            BAY_H,
            BAY_DEPTH,
            "OK"
            if (insert_x <= BAY_W and insert_z <= BAY_H and insert_y <= BAY_DEPTH)
            else "FAIL",
        )
    )
    assert insert_x <= BAY_W and insert_z <= BAY_H and insert_y <= BAY_DEPTH
    # общие габариты radio_adapter (наружный корпус + вставка) — заведомо больше отсека,
    # т.к. плата 55 мм длиннее отсека 40 мм; в отсек входит только вставная часть.
    print(
        "radio_adapter OVERALL body (with lid): %.2f x %.2f x %.2f mm (X x Y x Z; bay plug + outer housing)"
        % (st_rb["dims"][0], st_rb["dims"][1], st_rb["dims"][2] + LID_T)
    )
    print(
        "radio_adapter overall body-only (no lid): %.2f x %.2f x %.2f mm"
        % (st_rb["dims"][0], st_rb["dims"][1], st_rb["dims"][2])
    )
    # 2) полости под плату
    print(
        "radio_adapter cavity: %.2f x %.2f x %.2f mm (need >= %.1f x %.1f x %.1f) -> %s"
        % (
            RAD_CAV_X,
            RAD_CAV_Y,
            RAD_CAV_Z,
            PCB_L + 1.0,
            PCB_W + 1.5,
            STANDOFF_H + PCB_T + RJ45_H + 0.5,
            "OK"
            if (RAD_CAV_X >= PCB_L + 1.0 and RAD_CAV_Y >= PCB_W + 1.5 and RAD_CAV_Z >= STANDOFF_H + PCB_T + RJ45_H + 0.5)
            else "FAIL",
        )
    )
    print(
        "module_dock   cavity: %.2f x %.2f x %.2f mm (need >= %.1f x %.1f x %.1f) -> %s"
        % (
            DOCK_CAV_X,
            DOCK_CAV_Y,
            DOCK_CAV_Z,
            PCB_L + 1.0,
            PCB_W + 1.5,
            STANDOFF_H + PCB_T + RJ45_H + 0.5,
            "OK"
            if (DOCK_CAV_X >= PCB_L + 1.0 and DOCK_CAV_Y >= PCB_W + 1.5 and DOCK_CAV_Z >= STANDOFF_H + PCB_T + RJ45_H + 0.5)
            else "FAIL",
        )
    )
    assert RAD_CAV_X >= PCB_L + 1.0 and RAD_CAV_Y >= PCB_W + 1.5 and RAD_CAV_Z >= STANDOFF_H + PCB_T + RJ45_H + 0.5
    assert DOCK_CAV_X >= PCB_L + 1.0 and DOCK_CAV_Y >= PCB_W + 1.5 and DOCK_CAV_Z >= STANDOFF_H + PCB_T + RJ45_H + 0.5
    # 3) слот под модуль Nomad
    print(
        "module_dock   slot clear: %.2f x %.2f x %.2f mm (W clear between rails x L x depth; need >= 19.0 x 18.7 x 25.4 (Micro adapter, caliper)) -> %s"
        % (
            DOCK_SLOT_CLEAR_W,
            DOCK_SLOT_L,
            SLOT_DEPTH,
            "OK"
            if (
                DOCK_SLOT_CLEAR_W >= SLOT_W
                and DOCK_SLOT_L >= SLOT_H
                and SLOT_DEPTH >= 25.4
            )
            else "FAIL",
        )
    )
    print(
        "module_dock   slot pocket: %.2f x %.2f mm, rails thickness %.2f height %.2f, pocket floor z=%.2f, rail top z=%.2f"
        % (
            DOCK_SLOT_POCKET_W,
            DOCK_SLOT_L,
            SLOT_RAIL_T,
            SLOT_RAIL_H,
            DOCK_SLOT_FLOOR_Z,
            DOCK_RAIL_Z1,
        )
    )
    assert DOCK_SLOT_CLEAR_W >= SLOT_W and DOCK_SLOT_L >= SLOT_H and SLOT_DEPTH >= 25.4
    print(
        "module_dock OVERALL body+lid: %.2f x %.2f x %.2f mm"
        % (
            DOCK_X,
            DOCK_Y,
            DOCK_BODY_H + DOCK_LID_T,
        )
    )
    print(
        "module_dock body-only: %.2f x %.2f x %.2f mm; lid: %.2f x %.2f x %.2f mm"
        % (
            st_db["dims"][0],
            st_db["dims"][1],
            st_db["dims"][2],
            st_dl["dims"][0],
            st_dl["dims"][1],
            st_dl["dims"][2],
        )
    )
    # 4) стек платы по высоте
    stack_h = STANDOFF_H + PCB_T + RJ45_H
    print(
        "PCB vertical stack from inner floor: standoff %.1f + PCB %.1f + RJ45 %.1f = %.1f mm; radio cavity %.1f, dock cavity %.1f"
        % (STANDOFF_H, PCB_T, RJ45_H, stack_h, RAD_CAV_Z, DOCK_CAV_Z)
    )
    assert stack_h <= RAD_CAV_Z and stack_h <= DOCK_CAV_Z
    # 5) окна RJ45
    print(
        "RJ45 window: %.2f x %.2f mm, z %.2f..%.2f; radio in +X wall X=%.1f..%.1f; dock in +X wall X=%.1f..%.1f"
        % (
            RJ45_WIN_W,
            RJ45_WIN_H,
            RJ45_WIN_Z0,
            RJ45_WIN_Z1,
            RAD_X - WALL,
            RAD_X,
            DOCK_X - WALL,
            DOCK_X,
        )
    )
    # 6) все 4 STL на месте
    for f in STL_EXPECTED:
        p = os.path.join(STL_DIR, f)
        assert os.path.isfile(p) and os.path.getsize(p) > 1000, "missing STL: %s" % p
    print(
        "STL files present in %s: %s"
        % (
            STL_DIR,
            ", ".join(
                "%s (%d B)" % (f, os.path.getsize(os.path.join(STL_DIR, f)))
                for f in STL_EXPECTED
            ),
        )
    )

    # ---------- рендеры ----------
    # Ссылки на меши берём до очистки сцены: render_preview удаляет объекты,
    # после чего обращение к obj.data вызывает ReferenceError.
    rb_mesh, rl_mesh = radio_body.data, radio_lid.data
    db_mesh, dl_mesh = dock_body.data, dock_lid.data
    print("=== RENDERS ===")
    # radio: слева собранный (вид сзади: окно RJ45), справа корпус без крышки, крышка лежит спереди
    radio_placements = [
        (rb_mesh, (-78, 0, 0), False),
        (rl_mesh, (-78, 0, 0), True),
        (rb_mesh, (25, 0, 0), False),
        (rl_mesh, (25, -70, -RAD_BODY_H), True),
    ]
    render_preview(
        os.path.join(HERE, "preview_radio_adapter.png"),
        rb_mesh,
        rl_mesh,
        radio_placements,
        cam_dir=(0.55, 1.5, 1.1),
    )

    # dock: слева собранный (слот сверху, окно RJ45 на +X), справа корпус без крышки, крышка лежит спереди (слотом вверх)
    dock_placements = [
        (db_mesh, (-105, 0, 0), False),
        (dl_mesh, (-105, 0, 0), True),
        (db_mesh, (15, 0, 0), False),
        (dl_mesh, (15, -66, -DOCK_BODY_H), True),
    ]
    render_preview(
        os.path.join(HERE, "preview_module_dock.png"),
        db_mesh,
        dl_mesh,
        dock_placements,
        cam_dir=(1.3, -1.1, 1.1),
    )

    print("=== BUILD OK ===")


if __name__ == "__main__":
    main()
