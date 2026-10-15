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
// Meta-name registry for process units and devices.
// Naming convention:
//   Process side: <unit>.<device>.<set|wait>.<signal>
//     e.g. grind.plc.set.function / grind.plc.wait.function_state
//   Device side:  <device>.<read|write>.<signal>
//     e.g. plc.write.function / plc.read.function_state
// Binding rule: set <-> write, wait <-> read + auto-poll
// ============================================================
namespace wolif {
namespace meta {

// ==================== ????????????grind???????????? ====================
inline constexpr char kGrindOpen[]              = "grind.plc.open.connection";
inline constexpr char kGrindSetFunc[]           = "grind.plc.set.function";
inline constexpr char kGrindSetPwm[]            = "grind.plc.set.motor_pwm_cmd";
inline constexpr char kGrindSetProg[]           = "grind.plc.set.program_num";
inline constexpr char kGrindSetError[]          = "grind.plc.set.error";
inline constexpr char kGrindWaitFuncState[]     = "grind.plc.wait.function_state";
inline constexpr char kGrindSetFlexivTrig[]     = "grind.plc.set.flexiv_trig";
inline constexpr char kGrindForceSetFlexivTrig[]= "grind.plc.set.flexiv_trig";
inline constexpr char kGrindWaitFlexivState[]   = "grind.plc.wait.flexiv_state";
inline constexpr char kGrindGetTermination[]    = "grind.flexiv.get.grind_term";
inline constexpr char kGrindClose[]             = "grind.plc.close.connection";
inline constexpr char kGrindIsRun[]             = "grind.plc.wait.work_state";
inline constexpr char kGrindSleep[]             = "grind.sleep";

// ==================== ????????????cut???????????? ====================
inline constexpr char kCutOpen[]                = "cut.plc.open.connection";
inline constexpr char kCutSetFunc[]             = "cut.plc.set.function";
inline constexpr char kCutWaitFuncState[]       = "cut.plc.wait.function_state";
inline constexpr char kCutSetProg[]             = "cut.plc.set.program_num";
inline constexpr char kCutSetFlexivTrig[]       = "cut.plc.set.flexiv_trig";
inline constexpr char kCutWaitFlexivState[]     = "cut.plc.wait.flexiv_state";
inline constexpr char kCutGetTermination[]      = "cut.flexiv.get.cut_term";
inline constexpr char kCutClose[]               = "cut.plc.close.connection";
inline constexpr char kCutIsRun[]               = "cut.plc.wait.work_state";
inline constexpr char kCutForceSetFlexivTrig[]  = "cut.plc.set.flexiv_trig";

// ==================== ????????????rotate????????????????????? ====================
inline constexpr char kRotateSetFunc[]          = "rotate.plc.set.rotary_trig";
inline constexpr char kRotateWaitFuncState[]    = "rotate.plc.wait.rotary_state";
inline constexpr char kRotateSetRotaryPos[]     = "rotate.plc.set.rotary_tpos";
inline constexpr char kRotateSetRotaryTrig[]    = "rotate.plc.set.rotary_trig";
inline constexpr char kRotateWaitRotaryState[]  = "rotate.plc.wait.rotary_state";

// ==================== ????????????tool_change???????????? ====================
inline constexpr char kToolChangeGetToolPos[]   = "tool_change.plc.wait.tool_pos_state";
inline constexpr char kToolChangeSetFunc[]      = "tool_change.plc.set.program_num";
inline constexpr char kToolChangeWaitFuncState[]= "tool_change.plc.wait.function_state";
inline constexpr char kToolChangeSetProgNum[]   = "tool_change.plc.set.program_num";
inline constexpr char kToolChangeSetProgPos[]   = "tool_change.plc.set.program_pos";
inline constexpr char kToolChangeSetFlexivTrig[]= "tool_change.plc.set.flexiv_trig";
inline constexpr char kToolChangeWaitToolPos1[] = "tool_change.plc.wait.tool_pos_state";
inline constexpr char kToolChangeIsRun[]        = "tool_change.plc.wait.work_state";
inline constexpr char kToolChangeWaitToolPos2[] = "tool_change.plc.wait.tool_pos_state";
inline constexpr char kToolChangeWaitFlexivState[] = "tool_change.plc.wait.flexiv_state";

// ==================== ????????????tool_inspection?????????????????? ====================
inline constexpr char kToolInspectionSetFunc[]      = "tool_inspection.plc.set.function";
inline constexpr char kToolInspectionWaitFuncState[]= "tool_inspection.plc.wait.function_state";
inline constexpr char kToolInspectionSetProg[]      = "tool_inspection.plc.set.program_num";
inline constexpr char kToolInspectionSetFlexivTrig[]= "tool_inspection.plc.set.flexiv_trig";
inline constexpr char kToolInspectionWaitFlexivState[] = "tool_inspection.plc.wait.flexiv_state";
inline constexpr char kToolInspectionWaitFlexivState2[] = "tool_inspection.plc.wait.flexiv_state";
inline constexpr char kToolInspectionIsFlexivState[] = "tool_inspection.plc.wait.flexiv_state";
inline constexpr char kToolInspectionChangeToolState[] = "tool_inspection.plc.wait.tool_pos_state";

// ==================== ????????????coarse_localization??????????????? ====================
inline constexpr char kCoarseSetFunction[]      = "coarse.plc.set.function";
inline constexpr char kCoarseWaitFunctionState[]= "coarse.plc.wait.function_state";
inline constexpr char kCoarseSetAuboTpos[]      = "coarse.plc.set.aubo_tpos";
inline constexpr char kCoarseWaitAuboState[]    = "coarse.plc.wait.aubo_state";
inline constexpr char kCoarseSetRotaryTrig[]    = "coarse.plc.set.rotary_trig";
inline constexpr char kCoarseSetRotaryTpos[]    = "coarse.plc.set.rotary_tpos";
inline constexpr char kCoarseWaitRotaryState[]  = "coarse.plc.wait.rotary_state";
inline constexpr char kCoarseCaptureOffset[]    = "coarse.vision.read.capture_offset";

// ==================== ????????????precision_localization??????????????? ====================
inline constexpr char kPrecisionIsRun[]             = "precision.plc.wait.work_state";
inline constexpr char kPrecisionSetFunction[]       = "precision.plc.set.function";
inline constexpr char kPrecisionWaitFunctionState[] = "precision.plc.wait.function_state";
inline constexpr char kPrecisionSetAuboTpos[]       = "precision.plc.set.aubo_tpos";
inline constexpr char kPrecisionWaitAuboState[]     = "precision.plc.wait.aubo_state";
inline constexpr char kPrecisionGetLink[]           = "precision.srlink.get.link";
inline constexpr char kPrecisionSaveData[]          = "precision.save_data";
inline constexpr char kPrecisionErrorCheck[]        = "precision.plc.wait.error_state";
inline constexpr char kPrecisionValidate[]          = "precision.validate";
inline constexpr char kPrecisionSetRotaryTrig[]     = "precision.plc.set.rotary_trig";
inline constexpr char kPrecisionSetRotaryTpos[]     = "precision.plc.set.rotary_tpos";
inline constexpr char kPrecisionWaitRotaryState[]   = "precision.plc.wait.rotary_state";
inline constexpr char kPrecisionResistence[]        = "precision.resistence";

// ==================== ????????????flip_workpiece???????????? ====================
inline constexpr char kFlipSetFunc[]                = "flip_workpiece.plc.set.function";
inline constexpr char kFlipWaitFuncState[]          = "flip_workpiece.plc.wait.function_state";
inline constexpr char kFlipSetWorkTrig[]            = "flip_workpiece.plc.set.work_trig";
inline constexpr char kFlipWaitWorkState[]          = "flip_workpiece.plc.wait.work_state";

// ==================== ????????????finish_workpiece???????????? ====================
inline constexpr char kFinishSetFunc[]              = "finish_workpiece.plc.set.function";
inline constexpr char kFinishWaitFuncState[]        = "finish_workpiece.plc.wait.function_state";
inline constexpr char kFinishSetWorkTrig[]          = "finish_workpiece.plc.set.work_trig";
inline constexpr char kFinishWaitWorkState[]        = "finish_workpiece.plc.wait.work_state";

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
inline constexpr char kFlexivOpen[]             = "flexiv.open.connection";
inline constexpr char kFlexivClose[]            = "flexiv.close.connection";
inline constexpr char kFlexivGetGrindTerm[]     = "flexiv.get.grind_term";
inline constexpr char kFlexivGetCutTerm[]       = "flexiv.get.cut_term";
inline constexpr char kFlexivTest[]             = "flexiv.test.connection";

// ==================== ????????????Aubo / Rotary??????????????? ====================
inline constexpr char kAuboMove[]               = "aubo.move.robot";
inline constexpr char kAuboState[]              = "aubo.read.state";
inline constexpr char kRotaryMove[]             = "rotary.move.robot";
inline constexpr char kRotaryTrig[]             = "rotary.write.trig";
inline constexpr char kRotaryState[]            = "rotary.read.state";

// ==================== ????????????ToolMagazine???????????? ====================
inline constexpr char kToolInit[]               = "tool.init.magazine";
inline constexpr char kToolGetGrindPos[]        = "tool.get.grind_pos";
inline constexpr char kToolGetCutPos[]          = "tool.get.cut_pos";
inline constexpr char kToolGetPos[]             = "tool.get.pos";
inline constexpr char kToolReplenish[]          = "tool.write.replenish";
inline constexpr char kToolClear[]              = "tool.write.clear";
inline constexpr char kToolSave[]               = "tool.write.save";

// ==================== ????????????SRLink?????????/??????????????? ====================
inline constexpr char kSrlGetLink[]             = "srlink.get.link";
inline constexpr char kSrlGetLinkErrorCorrection[] = "srlink.get.link_error_correction";
inline constexpr char kSrlGetLinkHigh[]         = "srlink.get.link_high";

// ==================== ????????????Vision?????????/????????? ====================
inline constexpr char kVisionGetImage[]         = "vision.read.image";
// ==================== recipe ====================
inline constexpr char kMaterialGetGrindPos[] = "recipe.get.grind_pos";
inline constexpr char kMaterialGetCutPos[] = "recipe.get.cut_pos";
inline constexpr char kMaterialGetPos[] = "recipe.get.pos";
inline constexpr char kMaterialReplenish[] = "recipe.write.replenish";
inline constexpr char kMaterialClear[] = "recipe.write.clear";
inline constexpr char kMaterialSave[] = "recipe.write.save";
}  // namespace meta
}  // namespace wolif
#endif
