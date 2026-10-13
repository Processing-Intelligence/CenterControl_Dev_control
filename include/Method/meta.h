/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Central registry of 108 meta-name string constants (device-level + process-level).
 */
#ifndef __WOLIF_CENTER_CONTROL_META_META_H__
#define __WOLIF_CENTER_CONTROL_META_META_H__
// ============================================================
// ???????????????????????????????????????Node / Unit / ???????????????
// ???????????????<???>.<??????>.<??????>?????? grind.set_func / plc.write.function
//  - ??????????????????grind.* / cut.* / rotate.* / tool_change.* / tool_inspection.* / coarse.* / precision.*
//  - ??????????????????plc.* / flexiv.* / aubo.* / rotary.* / tool.* / srlink.* / vision.*
// ??????????????????????????? Open ?????????????????????????????? Unit ????????????????????????????????????
// ============================================================
namespace wolif {
namespace meta {

// ==================== ????????????grind???????????? ====================
inline constexpr char kGrindOpen[]              = "grind.open";
inline constexpr char kGrindSetFunc[]           = "grind.set_func";
inline constexpr char kGrindSetPwm[]            = "grind.set_pwm";
inline constexpr char kGrindSetProg[]           = "grind.set_prog";
inline constexpr char kGrindSetError[]          = "grind.set_error";
inline constexpr char kGrindWaitFuncState[]     = "grind.wait_func_state";
inline constexpr char kGrindSetFlexivTrig[]     = "grind.set_flexiv_trig";
inline constexpr char kGrindForceSetFlexivTrig[]= "grind.force_set_flexiv_trig";
inline constexpr char kGrindWaitFlexivState[]   = "grind.wait_flexiv_state";
inline constexpr char kGrindGetTermination[]    = "grind.get_termination";
inline constexpr char kGrindClose[]             = "grind.close";
inline constexpr char kGrindIsRun[]             = "grind.is_run";
inline constexpr char kGrindSleep[]             = "grind.sleep";

// ==================== ????????????cut???????????? ====================
inline constexpr char kCutOpen[]                = "cut.open";
inline constexpr char kCutSetFunc[]             = "cut.set_func";
inline constexpr char kCutWaitFuncState[]       = "cut.wait_func_state";
inline constexpr char kCutSetProg[]             = "cut.set_prog";
inline constexpr char kCutSetFlexivTrig[]       = "cut.set_flexiv_trig";
inline constexpr char kCutWaitFlexivState[]     = "cut.wait_flexiv_state";
inline constexpr char kCutGetTermination[]      = "cut.get_termination";
inline constexpr char kCutClose[]               = "cut.close";
inline constexpr char kCutIsRun[]               = "cut.is_run";
inline constexpr char kCutForceSetFlexivTrig[]  = "cut.force_set_flexiv_trig";

// ==================== ????????????rotate????????????????????? ====================
inline constexpr char kRotateSetFunc[]          = "rotate.set_func";
inline constexpr char kRotateWaitFuncState[]    = "rotate.wait_func_state";
inline constexpr char kRotateSetRotaryPos[]     = "rotate.set_rotary_pos";
inline constexpr char kRotateSetRotaryTrig[]    = "rotate.set_rotary_trig";
inline constexpr char kRotateWaitRotaryState[]  = "rotate.wait_rotary_state";

// ==================== ????????????tool_change???????????? ====================
inline constexpr char kToolChangeGetToolPos[]   = "tool_change.get_tool_pos";
inline constexpr char kToolChangeSetFunc[]      = "tool_change.set_func";
inline constexpr char kToolChangeWaitFuncState[]= "tool_change.wait_func_state";
inline constexpr char kToolChangeSetProgNum[]   = "tool_change.set_prog_num";
inline constexpr char kToolChangeSetProgPos[]   = "tool_change.set_prog_pos";
inline constexpr char kToolChangeSetFlexivTrig[]= "tool_change.set_flexiv_trig";
inline constexpr char kToolChangeWaitToolPos1[] = "tool_change.wait_tool_pos_state1";
inline constexpr char kToolChangeIsRun[]        = "tool_change.is_run";
inline constexpr char kToolChangeWaitToolPos2[] = "tool_change.wait_tool_pos_state2";
inline constexpr char kToolChangeWaitFlexivState[] = "tool_change.wait_flexiv_state";

// ==================== ????????????tool_inspection?????????????????? ====================
inline constexpr char kToolInspectionSetFunc[]      = "tool_inspection.set_func";
inline constexpr char kToolInspectionWaitFuncState[]= "tool_inspection.wait_func_state";
inline constexpr char kToolInspectionSetProg[]      = "tool_inspection.set_prog";
inline constexpr char kToolInspectionSetFlexivTrig[]= "tool_inspection.set_flexiv_trig";
inline constexpr char kToolInspectionWaitFlexivState[] = "tool_inspection.wait_flexiv_state";
inline constexpr char kToolInspectionWaitFlexivState2[] = "tool_inspection.wait_flexiv_state2";
inline constexpr char kToolInspectionIsFlexivState[] = "tool_inspection.is_flexiv_state";
inline constexpr char kToolInspectionChangeToolState[] = "tool_inspection.change_tool_state";

// ==================== ????????????coarse_localization??????????????? ====================
inline constexpr char kCoarseSetFunction[]      = "coarse.set_function";
inline constexpr char kCoarseWaitFunctionState[]= "coarse.wait_function_state";
inline constexpr char kCoarseSetAuboTpos[]      = "coarse.set_aubo_tpos";
inline constexpr char kCoarseWaitAuboState[]    = "coarse.wait_aubo_state";
inline constexpr char kCoarseSetRotaryTrig[]    = "coarse.set_rotary_trig";
inline constexpr char kCoarseSetRotaryTpos[]    = "coarse.set_rotary_tpos";
inline constexpr char kCoarseWaitRotaryState[]  = "coarse.wait_rotary_state";
inline constexpr char kCoarseCaptureOffset[]    = "coarse.capture_offset";

// ==================== ????????????precision_localization??????????????? ====================
inline constexpr char kPrecisionIsRun[]             = "precision.is_run";
inline constexpr char kPrecisionSetFunction[]       = "precision.set_function";
inline constexpr char kPrecisionWaitFunctionState[] = "precision.wait_function_state";
inline constexpr char kPrecisionSetAuboTpos[]       = "precision.set_aubo_tpos";
inline constexpr char kPrecisionWaitAuboState[]     = "precision.wait_aubo_state";
inline constexpr char kPrecisionGetLink[]           = "precision.get_link";
inline constexpr char kPrecisionSaveData[]          = "precision.save_data";
inline constexpr char kPrecisionErrorCheck[]        = "precision.error_check";
inline constexpr char kPrecisionValidate[]          = "precision.validate";
inline constexpr char kPrecisionSetRotaryTrig[]     = "precision.set_rotary_trig";
inline constexpr char kPrecisionSetRotaryTpos[]     = "precision.set_rotary_tpos";
inline constexpr char kPrecisionWaitRotaryState[]   = "precision.wait_rotary_state";
inline constexpr char kPrecisionResistence[]        = "precision.resistence";

// ==================== ????????????PLC ====================
inline constexpr char kPlcOpen[]                = "plc.open";
inline constexpr char kPlcClose[]               = "plc.close";
inline constexpr char kPlcReadFunctionState[]   = "plc.read.function_state";
inline constexpr char kPlcReadAuboState[]       = "plc.read.aubo_state";
inline constexpr char kPlcReadRotaryState[]     = "plc.read.rotary_state";
inline constexpr char kPlcReadWorkState[]       = "plc.read.work_state";
inline constexpr char kPlcReadFlexivState[]     = "plc.read.flexiv_state";
inline constexpr char kPlcReadErrorState[]      = "plc.read.error_state";
inline constexpr char kPlcReadToolPosState[]    = "plc.read.tool_pos_state";
inline constexpr char kPlcReadMotorParams[]     = "plc.read.motor_params";
inline constexpr char kPlcWriteFunction[]       = "plc.write.function";
inline constexpr char kPlcWriteAuboTpos[]       = "plc.write.aubo_tpos";
inline constexpr char kPlcWriteRotaryTpos[]     = "plc.write.rotary_tpos";
inline constexpr char kPlcWriteRotaryTrig[]     = "plc.write.rotary_trig";
inline constexpr char kPlcWriteProgramNum[]     = "plc.write.program_num";
inline constexpr char kPlcWriteFlexivTrig[]     = "plc.write.flexiv_trig";
inline constexpr char kPlcWriteProgramPos[]     = "plc.write.program_pos";
inline constexpr char kPlcWriteWorkTrig[]       = "plc.write.work_trig";
inline constexpr char kPlcWriteError[]          = "plc.write.error";
inline constexpr char kPlcWriteMotorPwmCmd[]    = "plc.write.motor_pwm_cmd";

// ==================== ????????????Flexiv????????????????????? ====================
inline constexpr char kFlexivOpen[]             = "flexiv.open";
inline constexpr char kFlexivClose[]            = "flexiv.close";
inline constexpr char kFlexivGetGrindTerm[]     = "flexiv.get_grind_term";
inline constexpr char kFlexivGetCutTerm[]       = "flexiv.get_cut_term";
inline constexpr char kFlexivTest[]             = "flexiv.test";

// ==================== ????????????Aubo / Rotary??????????????? ====================
inline constexpr char kAuboMove[]               = "aubo.move";
inline constexpr char kAuboState[]              = "aubo.state";
inline constexpr char kRotaryMove[]             = "rotary.move";
inline constexpr char kRotaryTrig[]             = "rotary.trig";
inline constexpr char kRotaryState[]            = "rotary.state";

// ==================== ????????????ToolMagazine???????????? ====================
inline constexpr char kToolInit[]               = "tool.init";
inline constexpr char kToolGetGrindPos[]        = "tool.get_grind_pos";
inline constexpr char kToolGetCutPos[]          = "tool.get_cut_pos";
inline constexpr char kToolGetPos[]             = "tool.get_pos";
inline constexpr char kToolReplenish[]          = "tool.replenish";
inline constexpr char kToolClear[]              = "tool.clear";
inline constexpr char kToolSave[]               = "tool.save";

// ==================== ????????????SRLink?????????/??????????????? ====================
inline constexpr char kSrlGetLink[]             = "srlink.get_link";
inline constexpr char kSrlGetLinkErrorCorrection[] = "srlink.get_link_error_correction";
inline constexpr char kSrlGetLinkHigh[]         = "srlink.get_link_high";

// ==================== ????????????Vision?????????/????????? ====================
inline constexpr char kVisionGetImage[]         = "vision.get_image";
// ==================== recipe ====================
inline constexpr char kMaterialGetGrindPos[] = "recipe.get_grind_pos";
inline constexpr char kMaterialGetCutPos[] = "recipe.get_cut_pos";
inline constexpr char kMaterialGetPos[] = "recipe.get_pos";
inline constexpr char kMaterialReplenish[] = "recipe.replenish";
inline constexpr char kMaterialClear[] = "recipe.clear";
inline constexpr char kMaterialSave[] = "recipe.save";
}  // namespace meta
}  // namespace wolif
#endif
