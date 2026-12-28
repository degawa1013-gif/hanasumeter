/* SPDX-License-Identifier: MIT
 * Muse の命令（SDK の noise_control.cpp に読み込まれる）。車を動かす・設定を変える命令は作らない（読むだけ）。 */
#pragma once
extern "C" char *hana_command_of_muse(const char *name, const char *params_json);
extern "C" bool hana_prog_command(const char *name, const cJSON *params, noise_ctrl_session_generation_t gen, const char *id);
static void hana_register_commands(cJSON *commands);
static bool hana_invoke(const char *command, cJSON *params, noise_ctrl_session_generation_t generation, const char *request_id);
#define PRODUCT_CONTROL_REGISTER_COMMANDS hana_register_commands
#define PRODUCT_CONTROL_INVOKE hana_invoke
