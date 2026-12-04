/* Non-client RTCW reach traversal. Movement remains owned by actor physics. */
#ifndef G_RTCW_NAV_H
#define G_RTCW_NAV_H

struct aas_actorroute_s;

#define RTCW_NAV_CONTROLLED 1
#define RTCW_NAV_NO_GRAVITY 2
#define RTCW_NAV_NO_STEP 4
#define RTCW_NAV_COMPLETE 8

typedef struct {
	int travelType, reachability, world, phase, startTime, nextTime;
	int moverModel, moverEnt, endFlags, failUntil, failedReach, failedWorld;
	vec3_t start, end, launchVelocity;
	float flightTime;
} rtcwNavState_t;

/* Call after normal desired movement is chosen, before actor physics. NULL
 * cancels traversal; an active traversal otherwise retains its original reach
 * until a physical landing/exit, despite AAS changing area in mid-movement.
 * NO_GRAVITY/NO_STEP apply to this frame only. Never directly sets origin. */
int G_RtcwNavUpdate( gentity_t *ent, rtcwNavState_t *nav,
	const struct aas_actorroute_s *route, vec3_t velocity, float speed, float dt );
void G_RtcwNavReset( rtcwNavState_t *nav );
int G_RtcwNavTravelFlags( void );

#endif
