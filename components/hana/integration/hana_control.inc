/* SPDX-License-Identifier: MIT
 * 登録の全体は 8,190 バイトまで。1 バイトでも超えると機器が登録されなくなるので、変えたら test/test_register.py で測る。 */
static void hana_register_commands(cJSON *commands) {
    cJSON *sc = cJSON_CreateObject();
    cJSON_AddItemToObject(sc, "path", string_param("the program: a .js file on your VM, e.g. workspace/hana-log/screens/main.js"));
    cJSON_AddItemToObject(sc, "code", string_param("or the program itself, only if under 8 KB"));
    cJSON_AddItemToObject(sc, "name", string_param("which screen, 1-16 letters, digits, - or _ (default: the file's name). Several become pages to swipe through"));
    cJSON_AddItemToObject(sc, "action", string_param("list, show, first (leftmost, shown at every start), undo (the previous version), redo, remove, standard (the built-in screen), or look: a picture of what is on now, or, with the parameters below, "
                                                     "of a rehearsal. look with path tries a program without installing it"));
    cJSON_AddItemToObject(sc, "scene", string_param("look: sample situation: driving, power, regen, light (red light), charging, quick, parked, low, cold, off, none (nothing read yet), night, day"));
    cJSON *wi = cJSON_CreateObject();
    cJSON_AddStringToObject(wi, "type", "object");
    cJSON_AddStringToObject(wi, "description", "look: values to pretend, e.g. {\"speed\":0,\"hour\":21.5,\"taps\":[[160,120]],\"shared\":{\"score\":88}}; all in PROGRAMS.md");
    cJSON_AddItemToObject(sc, "with", wi);
    cJSON_AddItemToObject(sc, "seconds", string_param("look: how long it runs before the picture"));
    cJSON_AddItemToObject(sc, "frames", string_param("look: 2-12 pictures in a row to see motion"));
    cJSON_AddItemToObject(sc, "every", string_param("look: seconds between them, default 0.1"));
    add_command(commands, "hana.screen",
                "Design the gadget's 320x240 touch screen in any way the user wishes, by writing a program for it: JavaScript drawing on an HTML canvas, "
                "with the car's live values and history. There are no templates: you are the designer. FIRST read workspace/hana-log/PROGRAMS.md. "
                "It is tried on the gadget before it is shown; the answer has errors with line numbers, layout warnings and paths of pictures (the screen, every situation side by side): "
                "open them, fix what is wrong, send it again.", nullptr, sc);
    cJSON_AddNumberToObject(cJSON_GetObjectItem(commands, "hana.screen"), "timeout_ms", 120000);
    cJSON *pr = cJSON_CreateObject();
    cJSON_AddItemToObject(pr, "path", string_param("the program: a .js file on your VM, e.g. workspace/hana-log/programs/cells.js"));
    cJSON_AddItemToObject(pr, "code", string_param("or the program itself, only if under 8 KB"));
    cJSON_AddItemToObject(pr, "name", string_param("1-16 letters, digits, - or _. Up to 4 programs run at once"));
    cJSON_AddItemToObject(pr, "action", string_param("list, start, stop, undo, redo, remove, or look: rehearse it with scene, with and seconds as in hana.screen and see what it did"));
    cJSON_AddItemToObject(pr, "scene", string_param("look: as in hana.screen"));
    cJSON *pw = cJSON_CreateObject();
    cJSON_AddStringToObject(pw, "type", "object");
    cJSON_AddStringToObject(pw, "description", "look: as in hana.screen");
    cJSON_AddItemToObject(pr, "with", pw);
    cJSON_AddItemToObject(pr, "seconds", string_param("look: up to 60"));
    add_command(commands, "hana.program",
                "Change how the gadget itself works, with a JavaScript program that runs in the background even when the screen is off: own calculations, "
                "logs (CSV on your VM), warnings, results for the screens. Language and manual as in hana.screen.", nullptr, pr);
    cJSON_AddNumberToObject(cJSON_GetObjectItem(commands, "hana.program"), "timeout_ms", 120000);
    cJSON *da = cJSON_CreateObject();
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddStringToObject(obj, "type", "object");
    cJSON_AddStringToObject(obj, "description", "values to add or replace, any JSON, 8 KB in total; null removes one");
    cJSON_AddItemToObject(da, "set", obj);
    cJSON_AddItemToObject(da, "clear", string_param("true: forget the old values first"));
    add_command(commands, "hana.data", "Give screens and programs values that don't come from the car (weather, calendar, a message...): they read them as data.<name>, "
                "and may change them. The answer has all current values; without parameters it only reads them.", nullptr, da);
    cJSON *hw = cJSON_CreateObject();
    cJSON_AddItemToObject(hw, "action", string_param("test (checks every part, 8 s, beeps and buzzes), keep, undo, reset"));
    cJSON *hs = cJSON_CreateObject();
    cJSON_AddStringToObject(hs, "type", "object");
    cJSON_AddStringToObject(hs, "description", "corrections of screen, touch, microphone, speaker, motion, battery; on trial for 60 s until keep");
    cJSON_AddItemToObject(hw, "set", hs);
    add_command(commands, "hana.hardware", "The gadget's own hardware and what is plugged into it: board, parts, health; correct it. Drivers for sensors, relays, lights... are "
                "programs (hw.*): workspace/hana-log/HARDWARE.md.", nullptr, hw);
    cJSON *ca = cJSON_CreateObject();
    cJSON_AddItemToObject(ca, "names", string_param("read these values now, comma-separated"));
    cJSON_AddItemToObject(ca, "text", string_param("or find names by a word"));
    cJSON_AddItemToObject(ca, "action", string_param("codes (trouble codes), before, after (what changed when the user did something), load, back, learn, test (NEWCAR.md)"));
    add_command(commands, "hana.car", "Everything the car's computers know: named values (engine or battery, motor, climate, totals), trouble codes. Read only: workspace/hana-log/CAR.md. "
                "Numbers without a name, or a car it doesn't know: FIRST read NEWCAR.md there.", nullptr, ca);
    cJSON_AddNumberToObject(cJSON_GetObjectItem(commands, "hana.car"), "timeout_ms", 120000);
    add_command(commands, "hana.status",
                "The recorder in the user's car: newest values, whether it is recording, its settings. It logs by itself while the car is on, "
                "to CSV files on your VM: read workspace/hana-log/README.md first and use them for history, graphs and reports.",
                nullptr, nullptr);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddItemToObject(o, "show", string_param("1 to 5 values for the built-in screen, comma-separated, the first one large: soc, power, "
                                                  "speed, temp, range, v12, soh, odo, volts, amps, cells, dash, rpm, torque, "
                                                  "aux, ac, heater, outside, coolant, oil, fuel"));
    cJSON_AddItemToObject(o, "interval_s", string_param("between recorded rows while driving, 2-60"));
    cJSON_AddItemToObject(o, "refresh_s", string_param("between readings for the screen while driving, from 0.2; 0 like interval_s"));
    cJSON_AddItemToObject(o, "upload_s", string_param("between uploads, 30-900"));
    cJSON_AddItemToObject(o, "brightness", string_param("5-100"));
    cJSON_AddItemToObject(o, "battery_min", string_param("it stays on without USB, 3-240"));
    cJSON_AddItemToObject(o, "volume", string_param("of your replies, 0-100"));
    cJSON_AddItemToObject(o, "screen_off_min", string_param("until the screen goes dark when the car is off, 0 never"));
    cJSON_AddItemToObject(o, "language", string_param("of its own screens: ja, en, auto"));
    cJSON_AddItemToObject(o, "units", string_param("shown there: km or mi, C or F, e.g. mi,F"));
    cJSON_AddItemToObject(o, "adapter", string_param("forget: look for another"));
    add_command(commands, "hana.configure", "Change the recorder's settings; send only what should change.", nullptr, o);
    cJSON *r = cJSON_CreateObject();
    cJSON_AddItemToObject(r, "items", string_param("comma-separated: temps, cells, 12v, range, climate, motor, engine"));
    cJSON_AddItemToObject(r, "interval_s", string_param("seconds between readings, 2-60, default 5"));
    cJSON_AddItemToObject(r, "minutes", string_param("how long, 1-240, default 30; 0 stops now and uploads"));
    cJSON_AddItemToObject(r, "label", string_param("short name put on every row (note column)"));
    add_command(commands, "hana.record", "Measure something closely from now, when the user asks. Rows land in the usual CSV files.", nullptr, r);
    cJSON *m = cJSON_CreateObject();
    cJSON_AddItemToObject(m, "text", string_param("what to write, up to about 16 Japanese characters"));
    add_command(commands, "hana.mark", "Put a mark on this moment in the record (note column).", m, nullptr);
    cJSON *a = cJSON_CreateObject();
    cJSON_AddItemToObject(a, "value", string_param("what to watch: the same names as hana.configure's show"));
    cJSON_AddItemToObject(a, "above", string_param("alert above this number"));
    cJSON_AddItemToObject(a, "below", string_param("alert below this number"));
    cJSON_AddItemToObject(a, "say", string_param("words for the screen, up to about 23 characters"));
    cJSON_AddItemToObject(a, "ask_muse", string_param("true: it also writes to this chat. Only if the user wants that"));
    cJSON_AddItemToObject(a, "remove", string_param("a value's name, or all: delete its alerts instead"));
    add_command(commands, "hana.alert", "Set, change or remove an alert, in km/h, km, C. The gadget watches by itself, with sound and a full-screen notice, even offline. "
                                        "hana.status lists them.", nullptr, a);
    add_command(commands, "hana.sync", "Send the unsent records now, before reading the files.", nullptr, nullptr);
}

static bool hana_invoke(const char *command, cJSON *params, noise_ctrl_session_generation_t generation, const char *request_id) {
    if (strncmp(command, "hana.", 5) != 0) return false;
    if (hana_prog_command(command, params, generation, request_id)) return true;   // 答えはあとで別のタスクから
    static const char *const known[] = {"hana.status", "hana.configure", "hana.sync", "hana.record", "hana.mark", "hana.alert"};
    bool ours = false;
    for (const char *k : known) ours = ours || strcmp(command, k) == 0;
    if (!ours) return false;
    char *in = params ? cJSON_PrintUnformatted(params) : nullptr;
    char *out = hana_command_of_muse(command, in);
    cJSON_free(in);
    cJSON *result = out ? cJSON_Parse(out) : nullptr;
    cJSON_free(out);
    if (!result) {
        result = cJSON_CreateObject();
        cJSON_AddBoolToObject(result, "ok", false);
        cJSON_AddStringToObject(cJSON_AddObjectToObject(result, "error"), "message", "out of memory");
    }
    queue_result(generation, request_id, result);
    return true;
}
