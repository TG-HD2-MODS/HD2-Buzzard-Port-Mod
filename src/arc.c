/* A bomb's flight, from its projectile row's numbers. */
#include "port.h"

#define STEP 0.002f

/* The metres a bomb goes forward before it has fallen `height`, thrown along (dx forward, dz up; a unit direction).
 * Negative: it did not come down within ten seconds. */
float ArcFall(const Round* r, float dx, float dz, float height, float* seconds)
{
    /* the game's air drag: the deceleration is k v^2 */
    float radius = r->calibre / 2000.0f;
    float k = radius * radius * 1.5707963f * 1.2f * r->drag / (r->mass / 1000.0f);
    float x = 0.0f, z = 0.0f, vx = dx * r->speed, vz = dz * r->speed;
    for (float t = 0.0f; t < 10.0f; t += STEP)
    {
        float v = sqrtf(vx * vx + vz * vz), z0 = z, x0 = x;
        vx -= k * v * vx * STEP;
        vz -= (k * v * vz + 9.82f * r->gravity) * STEP;
        x += vx * STEP;
        z += vz * STEP;
        if (z > -height) continue;
        float part = (-height - z0) / (z - z0);
        if (seconds != NULL) *seconds = t + part * STEP;
        return x0 + (x - x0) * part;
    }
    return -1.0f;
}

/* The direction (forward, up) that lands a bomb `lead` metres ahead and `height` down. 0: none found. */
int ArcAim(const Round* r, float lead, float height, float dir[2], float* seconds)
{
    float low = 0.0f, high = 1.4f; /* radians up from straight down: a bigger angle lands further on */
    for (int i = 0; i < 24; i++)
    {
        float mid = 0.5f * (low + high), x = ArcFall(r, sinf(mid), -cosf(mid), height, seconds);
        if (x < 0.0f || x > lead) high = mid;
        else low = mid;
    }
    float a = 0.5f * (low + high);
    dir[0] = sinf(a);
    dir[1] = -cosf(a);
    return fabsf(ArcFall(r, dir[0], dir[1], height, seconds) - lead) < 0.5f;
}
