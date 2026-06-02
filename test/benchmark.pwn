/* omp-cmd benchmark - reproduce the README numbers.
 *
 * Compile and run as a gamemode (it runs in main()). It dispatches the same
 * command N times and prints us/dispatch + commands/sec, for both a valid and an
 * unknown command, in both case modes.
 *
 *   N = 500000 dispatches per measurement.
 *
 * To compare against zcmd / I-ZCMD, compile their equivalent (a CMD: that does
 * g_sink++) and call CallLocalFunction("OnPlayerCommandText","is",0,cmd) in the
 * same loop - that's exactly how the README's head-to-head numbers were taken.
 */
#include <open.mp>

#define N 500000
new g_sink = 0;

// pretend everyone is level 5 so gated commands run
#define OMPCMD_LEVEL_PROVIDER BenchLevel
stock BenchLevel(playerid)
{
    #pragma unused playerid
    return 5;
}
#include <omp-cmd>

OCMD:charlie(playerid, params[], help)
{
    #pragma unused params
    if (help) return OHelp(playerid, 3, "");
    g_sink++;
    return 1;
}

CMD:delta(playerid, params[])
{
    #pragma unused params
    g_sink++;
    return 1;
}

stock RunBench(const label[], const cmd[])
{
    new c[24]; c[0] = 0; strcat(c, cmd, sizeof c);
    OmpCmd_Dispatch(0, c);                        // warm up
    new t0 = GetTickCount();
    for (new i = 0; i < N; i++) OmpCmd_Dispatch(0, c);
    new t1 = GetTickCount();
    new ms = t1 - t0; if (ms < 1) ms = 1;
    printf("[bench] %-22s %d in %d ms = %d/sec (%.3f us each)",
        label, N, t1 - t0, (N / ms) * 1000, float(ms) * 1000.0 / float(N));
}

main()
{
    printf("[bench] omp-cmd benchmark - N=%d dispatches per measurement", N);
#if defined OMPCMD_CASE_SENSITIVE
    printf("[bench] mode: CASE-SENSITIVE");
#else
    printf("[bench] mode: case-insensitive (default)");
#endif
    RunBench("valid (level-gated)",  "/charlie x");
    RunBench("valid (plain CMD)",    "/delta x");
    RunBench("unknown command",      "/nope x");
    printf("[bench] sink=%d (ignore; proves bodies ran)", g_sink);
}
