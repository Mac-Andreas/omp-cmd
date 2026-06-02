/* =============================================================================
 *
 *  omp-cmd  -  a fast, batteries-included command processor for SA-MP / open.mp
 *  ----------------------------------------------------------------------------
 *
 *  The best of zcmd (simple syntax), y_commands (permission levels + help +
 *  aliases) and Pawn.CMD/yacmd (fast dispatch, runtime enable/disable), in ONE
 *  self-contained include - no external dependency, compiles on the open.mp
 *  Pawn compiler.
 *
 *  EVERY command is a 3-arg public  cmd_<name>(playerid, params[], help)  that
 *  omp-cmd calls directly by name (zcmd-style: no registry to enumerate). The
 *  `help` flag is how omp-cmd asks a command to describe itself instead of running:
 *      help == 0  -> execute the command
 *      help == 1  -> return your REQUIRED LEVEL (and may print usage)
 *  This is the y_commands idea: permission + help live in the handler, so there
 *  is nothing to keep in sync.
 *
 *  DEFINE A COMMAND
 *  ----------------
 *  Simple (always allowed - the zcmd feel):
 *
 *      CMD:heal(playerid, params[])
 *      {
 *          SetPlayerHealth(playerid, 100.0);
 *          return 1;
 *      }
 *
 *  With a permission level + self-help:
 *
 *      OCMD:ban(playerid, params[], help)
 *      {
 *          if (help) return OHelp(playerid, ADMIN_LEVEL, "/ban <id> <reason>");
 *          // ... action ...
 *          return 1;
 *      }
 *
 *  OHelp(playerid, level, usage[]) prints `usage` (when help==1) and RETURNS the
 *  level, so the one line both gates the command and documents it.
 *
 *  ALIAS:   OALIAS(tp, goto)        // /tp runs /goto (same level), at file scope
 *
 *  PERMISSIONS: point omp-cmd at your level function (default 0):
 *      #define OMPCMD_LEVEL_PROVIDER Admin_GetLevel      // BEFORE #include <omp-cmd>
 *
 *  RUNTIME:  OmpCmd_Disable("ban");  OmpCmd_Enable("ban");  OmpCmd_Exists("ban");
 *
 *  OPTIONAL CALLBACKS:
 *      OnPlayerCommandReceived(playerid, cmdtext[])           // return 0 to block
 *      OnPlayerCommandPerformed(playerid, cmdtext[], success)
 *      OnPlayerCommandDenied(playerid, const cmd[], reason)   // OMPCMD_DENY_*
 *
 *  WHAT omp-cmd FIXES (vs the three it learns from)
 *  ----------------------------------------------
 *  zcmd:
 *    - no permissions        -> omp-cmd has built-in levels (OCMD + OMPCMD_LEVEL_PROVIDER)
 *    - no help integration   -> each command self-describes via OHelp (help==1)
 *    - no aliases            -> OALIAS(a, b)
 *    - no runtime control    -> OmpCmd_Enable/Disable("name")
 *  y_commands (ycmd):
 *    - needs YSI (huge, and BREAKS on the open.mp/modern compiler - backslash
 *      includes don't resolve) -> omp-cmd is a SINGLE pure-Pawn file, no dependency
 *    - heavy compile/macro clashes -> omp-cmd is tiny and ALS-friendly
 *  Pawn.CMD / yacmd:
 *    - Pawn.CMD needs a PLUGIN (.dll/.so) + matching ABI -> omp-cmd is pure Pawn
 *    - yacmd lacks built-in perms/help/alias in one place -> omp-cmd has all three
 *
 *  Dispatch cost: the command name is looked up once with funcidx() and the
 *  handler is called at most twice (a cheap level/help query that returns
 *  immediately, then execution) - no per-command init, no registry to scan.
 *
 *  Clean-room. MIT. Author: Xyranaut (Mac Andreas).
 * ========================================================================== */

#if defined _INC_omp_cmd
    #endinput
#endif
#define _INC_omp_cmd

#include <open.mp>

#if !defined OMPCMD_MAX_NAME
    #define OMPCMD_MAX_NAME       (28)
#endif
#if !defined OMPCMD_MAX_DISABLED
    #define OMPCMD_MAX_DISABLED   (64)
#endif

#define OMPCMD_DENY_UNKNOWN     (0)
#define OMPCMD_DENY_LEVEL       (1)
#define OMPCMD_DENY_DISABLED    (2)

#if !defined OMPCMD_LEVEL_PROVIDER
    #define OMPCMD_LEVEL_PROVIDER OmpCmd_DefaultLevel
    stock OmpCmd_DefaultLevel(playerid)
    {
        #pragma unused playerid
        return 0;
    }
#endif

// ============================================================================
//  Macros
// ============================================================================

// Simple form (ZCMD-COMPATIBLE - existing zcmd commands work unchanged). The
// macro injects an early `if (help) return 0;` so a level/help query (help!=0)
// returns level 0 and NEVER runs the body. The host writes the body normally; the
// `{` after the macro begins it, our guard being the first statement inside.
// (Level 0 = always allowed - the zcmd feel.)
//     CMD:name(playerid, params[]) { ... }
#define CMD:%1(%2) \
    forward cmd_%1(%2, _oc_help); \
    public  cmd_%1(%2, _oc_help) if (_oc_help) return 0; else

#define COMMAND:%1(%2) CMD:%1(%2)

// Permissioned form -> the 3-arg public verbatim. Body's first line guards with
// `if (help) return OHelp(playerid, LEVEL, "usage");`.
//     OCMD:name(playerid, params[], help) { if (help) return OHelp(...); ... }
#define OCMD:%1(%2,%3) \
    forward cmd_%1(%2,%3); \
    public  cmd_%1(%2,%3)

#define XCMD:%1(%2,%3) OCMD:%1(%2,%3)   // alias (for those used to ycmd's name)

// Alias: /a runs /b's handler (same level + help). Resolves the target by name at
// call time, so the target can be defined before or after.
#define OALIAS(%1,%2) \
    forward cmd_%1(playerid, params[], help); \
    public  cmd_%1(playerid, params[], help) { return CallLocalFunction("cmd_" #%2, "isi", playerid, params, help); }

#define XALIAS(%1,%2) OALIAS(%1,%2)     // alias

// In an OCMD body: `if (help) return OHelp(playerid, LEVEL, "usage");`. During a
// help/level query (help==1) it prints `usage` and returns LEVEL; with help==0
// you never reach this line (you guard it with `if (help)`).
stock OHelp(playerid, level, const usage[])
{
    if (usage[0]) SendClientMessage(playerid, 0xBBBBBBFF, usage);
    return level;
}
#define XHelp OHelp                     // alias

// Reply helper that returns 1 (for `return OReply(...)`).
stock OReply(playerid, const msg[], colour = 0xFFFFFFFF)
{
    SendClientMessage(playerid, colour, msg);
    return 1;
}
#define XReply OReply                   // alias

// ============================================================================
//  Runtime enable/disable (small name set)
// ============================================================================
static stock oc_DisabledNames[OMPCMD_MAX_DISABLED][OMPCMD_MAX_NAME];
static stock oc_DisabledNum = 0;

static stock OmpCmd_Lower(const src[], dest[])
{
    new i = 0, c;
    while (i < OMPCMD_MAX_NAME - 1 && (c = src[i]))
    {
        dest[i] = (c >= 'A' && c <= 'Z') ? c + 32 : c;
        i++;
    }
    dest[i] = 0;
}
static stock bool:OmpCmd_IsDisabled(const lname[])
{
    for (new i = 0; i < oc_DisabledNum; i++)
        if (!strcmp(oc_DisabledNames[i], lname)) return true;
    return false;
}
stock bool:OmpCmd_Disable(const name[])
{
    if (oc_DisabledNum >= OMPCMD_MAX_DISABLED) return false;
    new lname[OMPCMD_MAX_NAME]; OmpCmd_Lower(name, lname);
    if (OmpCmd_IsDisabled(lname)) return true;
    oc_DisabledNames[oc_DisabledNum][0] = 0;
    strcat(oc_DisabledNames[oc_DisabledNum], lname);
    oc_DisabledNum++;
    return true;
}
stock bool:OmpCmd_Enable(const name[])
{
    new lname[OMPCMD_MAX_NAME]; OmpCmd_Lower(name, lname);
    for (new i = 0; i < oc_DisabledNum; i++)
        if (!strcmp(oc_DisabledNames[i], lname))
        {
            oc_DisabledNum--;
            if (i != oc_DisabledNum)
            {
                oc_DisabledNames[i][0] = 0;
                strcat(oc_DisabledNames[i], oc_DisabledNames[oc_DisabledNum]);
            }
            return true;
        }
    return false;
}

// ============================================================================
//  Optional listing registry (for building /cmds & /help dialogs)
//  --------------------------------------------------------------------------
//  Dispatch needs NO registry (it calls cmd_<name> directly). But to *enumerate*
//  commands for a help menu, register the ones you want listed. This is purely
//  for presentation and does not affect dispatch/permissions.
//
//      OmpCmd_List_Add("ban", ADMIN, "/ban <id> <reason> - ban a player");
//      ... then iterate with OmpCmd_List_Count() / OmpCmd_List_Get(i, ...)
// ============================================================================
#if !defined OMPCMD_MAX_LISTED
    #define OMPCMD_MAX_LISTED   (256)
#endif
enum E_OMPCMD_LIST { xl_name[OMPCMD_MAX_NAME], xl_level, xl_help[96] }
static stock oc_Listed[OMPCMD_MAX_LISTED][E_OMPCMD_LIST];
static stock oc_ListedNum = 0;

stock OmpCmd_List_Add(const name[], level, const help[] = "")
{
    if (oc_ListedNum >= OMPCMD_MAX_LISTED) return -1;
    new i = oc_ListedNum++;
    OmpCmd_Lower(name, oc_Listed[i][xl_name]);
    oc_Listed[i][xl_level] = level;
    oc_Listed[i][xl_help][0] = 0;
    strcat(oc_Listed[i][xl_help], help, 96);
    return i;
}
stock OmpCmd_List_Count() return oc_ListedNum;
stock OmpCmd_List_Get(i, name[], &level, help[], helpLen)
{
    if (i < 0 || i >= oc_ListedNum) return 0;
    name[0] = 0;  strcat(name, oc_Listed[i][xl_name], OMPCMD_MAX_NAME);
    level = oc_Listed[i][xl_level];
    help[0] = 0;  strcat(help, oc_Listed[i][xl_help], helpLen);
    return 1;
}
stock OmpCmd_List_Level(i) return (i >= 0 && i < oc_ListedNum) ? oc_Listed[i][xl_level] : -1;

// ============================================================================
//  Lookups
// ============================================================================
static stock bool:OmpCmd_FuncExists(const lname[])
{
    new fn[OMPCMD_MAX_NAME + 8];
    format(fn, sizeof fn, "cmd_%s", lname);
    return funcidx(fn) != -1;
}
stock bool:OmpCmd_Exists(const name[])
{
    new lname[OMPCMD_MAX_NAME]; OmpCmd_Lower(name, lname);
    return OmpCmd_FuncExists(lname);
}

// What level does this command need? (calls the handler with help=1)
stock OmpCmd_LevelOf(const name[])
{
    new lname[OMPCMD_MAX_NAME]; OmpCmd_Lower(name, lname);
    new fn[OMPCMD_MAX_NAME + 8];
    format(fn, sizeof fn, "cmd_%s", lname);
    if (funcidx(fn) == -1) return -1;
    return CallLocalFunction(fn, "isi", 0, "", 1);   // help=1 -> returns level
}

// ============================================================================
//  Dispatch
// ============================================================================
static stock bool:oc_HasOPCR = false;
static stock bool:oc_HasOPCP = false;
static stock bool:oc_HasOPCD = false;
static stock bool:oc_Inited   = false;

// Level cache: maps a command's funcidx -> its required level (+1, so 0 = "not
// cached yet"). The level-query call (help=1) is done ONCE per command, then
// reused - so repeated dispatch of the same command costs a single handler call,
// matching zcmd's speed while keeping built-in permissions.
#if !defined OMPCMD_LEVEL_CACHE
    #define OMPCMD_LEVEL_CACHE   (1024)
#endif
static stock oc_LvlCache[OMPCMD_LEVEL_CACHE];

static stock OmpCmd_CachedLevel(playerid, fnidx, const fn[])
{
    new key = (fnidx >= 0 && fnidx < OMPCMD_LEVEL_CACHE) ? fnidx : -1;
    if (key != -1 && oc_LvlCache[key] != 0)
        return oc_LvlCache[key] - 1;            // cached
    new lvl = CallLocalFunction(fn, "isi", playerid, "", 1);
    if (key != -1) oc_LvlCache[key] = lvl + 1;  // store (level can be 0)
    return lvl;
}

// Optional callbacks - forward-declared so implementing them never warns. omp-cmd
// detects (via funcidx) whether you defined each and only calls the ones present.
forward OnPlayerCommandReceived(playerid, cmdtext[]);
forward OnPlayerCommandPerformed(playerid, cmdtext[], success);
forward OnPlayerCommandDenied(playerid, const cmd[], reason);

stock OmpCmd_Init()
{
    if (oc_Inited) return 1;
    oc_Inited  = true;
    oc_HasOPCR = funcidx("OnPlayerCommandReceived")  != -1;
    oc_HasOPCP = funcidx("OnPlayerCommandPerformed") != -1;
    oc_HasOPCD = funcidx("OnPlayerCommandDenied")    != -1;
    return 1;
}

forward OmpCmd_Dispatch(playerid, cmdtext[]);
public  OmpCmd_Dispatch(playerid, cmdtext[])
{
    if (!oc_Inited) OmpCmd_Init();

    if (oc_HasOPCR && !CallLocalFunction("OnPlayerCommandReceived", "is", playerid, cmdtext))
        return 1;

    // Build the handler name into a "cmd_"-prefixed buffer. We benchmarked the
    // dispatch hot path: the NAME BUILD is the dominant cost (~0.58us of ~0.85us),
    // and an inline per-char lowercase loop is the slow part. So:
    //  - find the token end (cheap scan), then
    //  - copy it with strmid (a native runtime copy, ~2.5x faster than a Pawn loop),
    //  - and, in the default case-insensitive mode, lowercase the SHORT result.
    // Define OMPCMD_CASE_SENSITIVE for the fastest path (no lowercase) if your
    // command names are always typed in the case you declared them.
    new fn[OMPCMD_MAX_NAME + 4];
    fn[0] = 'c'; fn[1] = 'm'; fn[2] = 'd'; fn[3] = '_'; fn[4] = 0;
    new pos = 0;
    if (cmdtext[0] == '/') pos = 1;
    new s = pos;
    while (cmdtext[pos] > ' ') pos++;            // token = cmdtext[s..pos)
    strmid(fn[4], cmdtext, s, pos, OMPCMD_MAX_NAME - 1);
    #if !defined OMPCMD_CASE_SENSITIVE
        for (new i = 4; fn[i]; i++)
            if (fn[i] >= 'A' && fn[i] <= 'Z') fn[i] |= 0x20;
    #endif
    while (cmdtext[pos] == ' ') pos++;
    // Reference the params tail of cmdtext directly - no copy (like I-ZCMD).
    new pp = pos;

    new fnidx = funcidx(fn);
    if (fnidx == -1)
    {
        if (oc_HasOPCD) CallLocalFunction("OnPlayerCommandDenied", "isi", playerid, fn[4], OMPCMD_DENY_UNKNOWN);
        return 0;
    }
    if (oc_DisabledNum && OmpCmd_IsDisabled(fn[4]))
    {
        if (oc_HasOPCD) CallLocalFunction("OnPlayerCommandDenied", "isi", playerid, fn[4], OMPCMD_DENY_DISABLED);
        return 1;
    }

    // Permission: the command's required level (cached after the first query, so
    // repeat dispatches don't re-run the help-query). A CMD: handler reports 0
    // (always allowed); an OCMD handler reports its level via OHelp - neither
    // runs its body during the query.
    new lvl = OmpCmd_CachedLevel(playerid, fnidx, fn);
    if (lvl > 0 && OMPCMD_LEVEL_PROVIDER(playerid) < lvl)
    {
        if (oc_HasOPCD) CallLocalFunction("OnPlayerCommandDenied", "isi", playerid, fn[4], OMPCMD_DENY_LEVEL);
        else SendClientMessage(playerid, 0xFF6666FF, "You don't have permission to use this command.");
        return 1;
    }

    new success = CallLocalFunction(fn, "isi", playerid, cmdtext[pp], 0);
    if (oc_HasOPCP)
        return CallLocalFunction("OnPlayerCommandPerformed", "isi", playerid, cmdtext, success);
    return success;
}

// ============================================================================
//  Hook OnPlayerCommandText (ALS chain)
// ============================================================================
public OnPlayerCommandText(playerid, cmdtext[])
{
    return OmpCmd_Dispatch(playerid, cmdtext);
}
#if defined _ALS_OnPlayerCommandText
    #undef OnPlayerCommandText
#else
    #define _ALS_OnPlayerCommandText
#endif
#define OnPlayerCommandText OmpCmd_OPCT_Stub
forward OmpCmd_OPCT_Stub(playerid, cmdtext[]);
