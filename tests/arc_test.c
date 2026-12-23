/* Checks the bombs' arcs without the game: gcc -Isrc -I<mod-sdk> '-D__declspec(x)=' tests/arc_test.c src/arc.c -lm */
#include "port.h"

int main(void)
{
    static const Round rounds[] = {{500.0f, 5.0f, 0.5f, 50.0f, 500.0f}, {1000.0f, 1.0f, 0.5f, 25.0f, 500.0f}};
    int bad = 0;
    for (int i = 0; i < 2; i++)
        for (float lead = 60.0f; lead <= 160.0f; lead += 20.0f)
        {
            float dir[2], seconds = 0.0f, at;
            int ok = ArcAim(&rounds[i], lead, 180.0f, dir, &seconds);
            at = ArcFall(&rounds[i], dir[0], dir[1], 180.0f, NULL);
            printf("bomb %d, %3.0f m ahead: lands at %.2f m after %.2f s, %.0f degrees below level, straight aim %.0f\n", i, (double)lead, (double)at,
                   (double)seconds, (double)(atan2f(-dir[1], dir[0]) * 57.2958f), (double)(atan2f(180.0f, lead) * 57.2958f));
            bad += !ok || fabsf(at - lead) > 0.5f;
        }
    /* no air: the textbook fall */
    Round plain = {50.0f, 1.0f, 0.0f, 50.0f, 500.0f};
    float seconds, x = ArcFall(&plain, 1.0f, 0.0f, 180.0f, &seconds), want = sqrtf(2.0f * 180.0f / 9.82f);
    bad += fabsf(seconds - want) > 0.01f || fabsf(x - 50.0f * want) > 0.5f;
    printf("%s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
