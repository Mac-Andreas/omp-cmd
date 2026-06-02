/* omp-cmd example - a tiny admin-ish filterscript showing every feature. */
#define FILTERSCRIPT
#include <open.mp>

// 1) Tell omp-cmd how to read a player's permission level (here: RCON = level 5).
#define OMPCMD_LEVEL_PROVIDER MyLevel
stock MyLevel(playerid) { return IsPlayerAdmin(playerid) ? 5 : 0; }

#include <omp-cmd>

#define LEVEL_MOD    (1)
#define LEVEL_ADMIN  (3)

// --- simple command (zcmd-style): always allowed, gate yourself if needed ---
CMD:pos(playerid, params[])
{
    #pragma unused params
    new Float:x, Float:y, Float:z;
    GetPlayerPos(playerid, x, y, z);
    new m[64]; format(m, sizeof m, "Pos: %.1f, %.1f, %.1f", x, y, z);
    return OReply(playerid, m);
}

// --- gated command with self-help (level + usage in one line) ---------------
OCMD:kick(playerid, params[], help)
{
    if (help) return OHelp(playerid, LEVEL_MOD, "/kick <id> - kick a player");
    new id = strval(params);
    if (!IsPlayerConnected(id)) return OReply(playerid, "Player not connected.", 0xFF6666FF);
    Kick(id);
    return OReply(playerid, "Player kicked.", 0x66FF66FF);
}

OCMD:heal(playerid, params[], help)
{
    if (help) return OHelp(playerid, LEVEL_ADMIN, "/heal <id> - full health");
    new id = strval(params);
    if (!IsPlayerConnected(id)) return OReply(playerid, "Player not connected.", 0xFF6666FF);
    SetPlayerHealth(id, 100.0);
    return OReply(playerid, "Player healed.", 0x66FF66FF);
}

// --- alias: /slay runs /kick ------------------------------------------------
OALIAS(slay, kick)

// --- a /cmds dialog from the listing registry -------------------------------
public OnFilterScriptInit()
{
    // register the commands we want to appear in /cmds (presentation only)
    OmpCmd_List_Add("pos",  0,           "/pos - show your position");
    OmpCmd_List_Add("kick", LEVEL_MOD,   "/kick <id> - kick a player");
    OmpCmd_List_Add("heal", LEVEL_ADMIN, "/heal <id> - full health");
    print("[omp-cmd-example] loaded.");
    return 1;
}

CMD:cmds(playerid, params[])
{
    #pragma unused params
    new body[1024], name[28], help[96], lvl;
    new myLevel = MyLevel(playerid);
    for (new i = 0, c = OmpCmd_List_Count(); i < c; i++)
    {
        OmpCmd_List_Get(i, name, lvl, help, sizeof help);
        if (lvl > myLevel) continue;            // hide what they can't use
        strcat(body, help); strcat(body, "\n");
    }
    ShowPlayerDialog(playerid, 9000, DIALOG_STYLE_MSGBOX, "Commands", body, "Close", "");
    return 1;
}

// optional: log denials
public OnPlayerCommandDenied(playerid, const cmd[], reason)
{
    if (reason == OMPCMD_DENY_LEVEL)
        printf("[omp-cmd] %d denied /%s (no permission)", playerid, cmd);
    return 1;
}
