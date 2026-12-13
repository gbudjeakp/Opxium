#include "physics_internal.h"
#include <stdio.h>
#include <string.h>

// A joint is a list of demands on the speed of B as seen from A: "not along x", "not around y".
// Each is one row. What a joint leaves free has no row.
//
// Contacts are solved one by one, a few times over. For joints that is not good enough: with a
// heavy ball at the end of a chain, every link only learns about the weight from the next one, and
// it would take hundreds of rounds before the nail holds it. So joints that hang together are
// solved together, as a set of equations.

#define PULL_BACK 0.2f   // part of an error that is put right each step
#define YIELD     3e-5   // how much a fixed row gives way, as part of what a push moves anyway
#define SLOT_LIMIT  5    // places in OPXJoint.pushes; those before are for what is held fixed
#define SLOT_MOTOR  6
#define SLOT_SPRING 7
#define PI 3.14159265f

// ── Making and changing joints ────────────────────────────────────────────────

OPXJoint* opx_joint_get(OPXPhysicsWorld* world, uint32_t id) {
    return id < world->jointCount && world->joints[id].active ? &world->joints[id] : NULL;
}

static uint32_t* next_of(OPXJoint* joint, uint32_t body) {
    return joint->bodyA == body ? &joint->nextOfA : &joint->nextOfB;
}

static void wake_both(OPXPhysicsWorld* world, const OPXJoint* j) {
    opx_body_wake(world, j->bodyA);
    opx_body_wake(world, j->bodyB);
}

// Any direction at right angles to this one
static Vec3 sideways(Vec3 axis) {
    return vec3_norm(vec3_cross(axis, fabsf(axis.x) < 0.6f ? vec3(1, 0, 0) : vec3(0, 1, 0)));
}

static uint32_t add_joint(OPXPhysicsWorld* world, OPXJointType type, uint32_t bodyA, uint32_t bodyB,
                          Vec3 pointA, Vec3 pointB, Vec3 axis) {
    const OPXRigidBody *a = opx_body_get(world, bodyA), *b = opx_body_get(world, bodyB);
    if (!a || !b || a == b) {
        fprintf(stderr, "[Opxium Physics] Cannot join body %u to body %u: %s\n", bodyA, bodyB,
                a && a == b ? "they are the same" : "one does not exist");
        return OPX_INVALID_BODY;
    }
    uint32_t id = world->freeJoint;
    if (id != OPX_INVALID_BODY) {
        world->freeJoint = world->joints[id].nextOfA;
    } else {
        if (!opx_physics_reserve(&world->joints, &world->jointCapacity, world->jointCount + 1, sizeof(OPXJoint)))
            return OPX_INVALID_BODY;
        id = world->jointCount++;
    }
    Quat intoA = opx_undo(a->rotation), intoB = opx_undo(b->rotation);
    axis = vec3_len(axis) > 0.0f ? vec3_norm(axis) : vec3(0, 0, 1);
    OPXJoint* j = &world->joints[id];
    *j = (OPXJoint){
        .type = type, .bodyA = bodyA, .bodyB = bodyB, .active = true,
        .anchorA = quat_rotate(intoA, vec3_sub(pointA, a->position)),
        .anchorB = quat_rotate(intoB, vec3_sub(pointB, b->position)),
        .axisA = quat_rotate(intoA, axis), .axisB = quat_rotate(intoB, axis),
        .startTurn = quat_mul(intoA, b->rotation),
        .nextOfA = a->firstJoint, .nextOfB = b->firstJoint,
    };
    j->sideA = sideways(j->axisA);
    world->bodies[bodyA].firstJoint = world->bodies[bodyB].firstJoint = id;
    wake_both(world, j);
    return id;
}

uint32_t opx_joint_ball(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 point) {
    return add_joint(world, OPX_JOINT_BALL, bodyA, bodyB, point, point, vec3_zero());
}

uint32_t opx_joint_hinge(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 point, Vec3 axis) {
    return add_joint(world, OPX_JOINT_HINGE, bodyA, bodyB, point, point, axis);
}

// Sliders and welds hold a body by its middle
static uint32_t join_middle(OPXPhysicsWorld* world, OPXJointType type, uint32_t bodyA, uint32_t bodyB, Vec3 axis) {
    const OPXRigidBody* b = opx_body_get(world, bodyB);
    Vec3 point = b ? b->position : vec3_zero();
    return add_joint(world, type, bodyA, bodyB, point, point, axis);
}

uint32_t opx_joint_slider(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 axis) {
    return join_middle(world, OPX_JOINT_SLIDER, bodyA, bodyB, axis);
}

uint32_t opx_joint_weld(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB) {
    return join_middle(world, OPX_JOINT_WELD, bodyA, bodyB, vec3_zero());
}

static uint32_t join_distance(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 pointA, Vec3 pointB, float least) {
    uint32_t id = add_joint(world, OPX_JOINT_DISTANCE, bodyA, bodyB, pointA, pointB, vec3_zero());
    OPXJoint* j = opx_joint_get(world, id);
    if (!j) return id;
    j->most = j->springRest = vec3_len(vec3_sub(pointB, pointA));
    j->least   = least * j->most;
    j->limited = true;
    return id;
}

uint32_t opx_joint_rod(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 pointA, Vec3 pointB) {
    return join_distance(world, bodyA, bodyB, pointA, pointB, 1.0f);
}

uint32_t opx_joint_rope(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 pointA, Vec3 pointB) {
    return join_distance(world, bodyA, bodyB, pointA, pointB, 0.0f);
}

uint32_t opx_joint_spring(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 pointA, Vec3 pointB,
                          float frequency, float damping) {
    uint32_t id = join_distance(world, bodyA, bodyB, pointA, pointB, 0.0f);
    OPXJoint* j = opx_joint_get(world, id);
    if (!j) return id;
    j->limited = false;
    opx_joint_set_spring(world, id, frequency, damping);
    return id;
}

void opx_joint_remove(OPXPhysicsWorld* world, uint32_t id) {
    OPXJoint* j = opx_joint_get(world, id);
    if (!j) return;
    wake_both(world, j);
    for (int side = 0; side < 2; side++) {
        uint32_t body = side == 0 ? j->bodyA : j->bodyB, *link = &world->bodies[body].firstJoint;
        while (*link != id) link = next_of(&world->joints[*link], body);
        *link = *next_of(j, body);
    }
    j->active  = false;
    j->nextOfA = world->freeJoint;
    world->freeJoint = id;
}

void opx_joint_set_limits(OPXPhysicsWorld* world, uint32_t id, float least, float most) {
    OPXJoint* j = opx_joint_get(world, id);
    if (!j) return;
    j->limited = true;
    j->least   = fminf(least, most);
    j->most    = fmaxf(least, most);
    wake_both(world, j);
}

void opx_joint_set_motor(OPXPhysicsWorld* world, uint32_t id, float speed, float strength) {
    OPXJoint* j = opx_joint_get(world, id);
    if (!j) return;
    if (j->motorSpeed != speed || j->motorStrength != strength) wake_both(world, j);
    j->motorSpeed    = speed;
    j->motorStrength = strength;
}

void opx_joint_set_spring(OPXPhysicsWorld* world, uint32_t id, float frequency, float damping) {
    OPXJoint* j = opx_joint_get(world, id);
    if (!j) return;
    j->springFrequency = frequency;
    j->springDamping   = damping;
    wake_both(world, j);
}

bool opx_bodies_joined(const OPXPhysicsWorld* world, uint32_t a, uint32_t b) {
    for (uint32_t id = world->bodies[a].firstJoint; id != OPX_INVALID_BODY;) {
        const OPXJoint* j = &world->joints[id];
        if (!j->bodiesCollide && (j->bodyA == b || j->bodyB == b)) return true;
        id = j->bodyA == a ? j->nextOfA : j->nextOfB;
    }
    return false;
}

// ── Where a joint is now ──────────────────────────────────────────────────────

void opx_joint_points(const OPXPhysicsWorld* world, uint32_t id, Vec3* pointA, Vec3* pointB) {
    *pointA = *pointB = vec3_zero();
    if (id >= world->jointCount || !world->joints[id].active) return;
    const OPXJoint* j = &world->joints[id];
    const OPXRigidBody *a = &world->bodies[j->bodyA], *b = &world->bodies[j->bodyB];
    *pointA = vec3_add(a->position, quat_rotate(a->rotation, j->anchorA));
    *pointB = vec3_add(b->position, quat_rotate(b->rotation, j->anchorB));
}

// How far B has turned as seen from A since the joint was made, in the world: the axis times
// twice the sine of half the angle, which for the small errors this is used for is the angle
static Vec3 turned(const OPXJoint* j, const OPXRigidBody* a, const OPXRigidBody* b) {
    Quat error = quat_mul(b->rotation, opx_undo(quat_mul(a->rotation, j->startTurn)));
    return vec3_scale(vec3(error.x, error.y, error.z), error.w < 0.0f ? -2.0f : 2.0f);
}

float opx_joint_value(const OPXPhysicsWorld* world, uint32_t id) {
    if (id >= world->jointCount || !world->joints[id].active) return 0.0f;
    const OPXJoint* j = &world->joints[id];
    const OPXRigidBody *a = &world->bodies[j->bodyA], *b = &world->bodies[j->bodyB];
    if (j->type == OPX_JOINT_HINGE) {
        Quat turn = quat_mul(quat_mul(opx_undo(a->rotation), b->rotation), opx_undo(j->startTurn));
        float angle = 2.0f * atan2f(vec3_dot(vec3(turn.x, turn.y, turn.z), j->axisA), turn.w);
        return angle > PI ? angle - 2.0f * PI : angle < -PI ? angle + 2.0f * PI : angle;
    }
    Vec3 pointA, pointB;
    opx_joint_points(world, id, &pointA, &pointB);
    Vec3 between = vec3_sub(pointB, pointA);
    if (j->type == OPX_JOINT_SLIDER) return vec3_dot(between, quat_rotate(a->rotation, j->axisA));
    return j->type == OPX_JOINT_DISTANCE ? vec3_len(between) : 0.0f;
}

// ── Solving ───────────────────────────────────────────────────────────────────

static void push_row(OPXPhysicsWorld* world, const JointRow* r, float amount) {
    const Solver *sa = &world->work->solvers[r->a], *sb = &world->work->solvers[r->b];
    OPXRigidBody *a = &world->bodies[r->a], *b = &world->bodies[r->b];
    Vec3 push = vec3_scale(r->direction, amount);
    if (!a->isStatic) {
        a->velocity   = vec3_sub(a->velocity, opx_multiply(push, sa->invMass));
        a->angularVel = vec3_sub(a->angularVel, opx_turn_by(sa, vec3_scale(r->turnA, amount)));
    }
    if (!b->isStatic) {
        b->velocity   = vec3_add(b->velocity, opx_multiply(push, sb->invMass));
        b->angularVel = vec3_add(b->angularVel, opx_turn_by(sb, vec3_scale(r->turnB, amount)));
    }
}

// How much a push of 1 along row q changes the speed along row r. The two may belong to different
// joints: then it passes through a body that both hold.
static double give(const OPXPhysicsWorld* world, const JointRow* r, const JointRow* q) {
    const uint32_t bodyR[2] = {r->a, r->b}, bodyQ[2] = {q->a, q->b};
    const Vec3 *turnR[2] = {&r->turnA, &r->turnB}, *turnQ[2] = {&q->turnA, &q->turnB};
    double g = 0.0;
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 2; j++) {
            if (bodyR[i] != bodyQ[j]) continue;
            const Solver* s = &world->work->solvers[bodyR[i]];
            double part = (double)vec3_dot(opx_multiply(r->direction, s->invMass), q->direction) +
                          (double)vec3_dot(*turnR[i], opx_turn_by(s, *turnQ[j]));
            g += i == j ? part : -part;   // A is pushed the other way than B
        }
    }
    return g;
}

static float speed_along(const OPXPhysicsWorld* world, const JointRow* r) {
    const OPXRigidBody *a = &world->bodies[r->a], *b = &world->bodies[r->b];
    return vec3_dot(r->direction, vec3_sub(b->velocity, a->velocity)) +
           vec3_dot(r->turnB, b->angularVel) - vec3_dot(r->turnA, a->angularVel);
}

// Prepares the equations "give * push = change of speed" of the fixed rows for solving: splits
// the table of gives into a lower triangle times its own mirror image (Cholesky). Line i of the
// triangle has i + 1 numbers, so it starts after 1 + 2 + ... + i others.
static double* line(const OPXPhysicsWorld* world, const JointBlock* block, int i) {
    return &world->work->factors[block->firstFactor + (uint32_t)(i * (i + 1) / 2)];
}

static bool factorize(OPXPhysicsWorld* world, JointBlock* block) {
    struct OPXPhysicsWork* work = world->work;
    uint32_t size = (uint32_t)(block->fixed * (block->fixed + 1) / 2);
    if (!opx_physics_reserve(&work->factors, &work->factorCapacity, work->factorCount + size, sizeof(double))) return false;
    block->firstFactor = work->factorCount;
    work->factorCount += size;
    const JointRow* rows = &work->rows[block->firstRow];
    for (int i = 0; i < block->fixed; i++) {
        double *at = line(world, block, i), whole = give(world, &rows[i], &rows[i]);
        for (int j = 0; j <= i; j++) {
            const double* above = line(world, block, j);
            double left = i == j ? whole * (1.0 + YIELD) : give(world, &rows[i], &rows[j]);
            for (int k = 0; k < j; k++) left -= at[k] * above[k];
            // Without YIELD nothing would be left when the rows before this one hold it already,
            // like the second hinge of a door, and almost nothing would mean enormous pushes
            if (i == j) at[i] = left > 0.0 ? sqrt(left) : 0.0;
            else at[j] = above[j] > 0.0 ? left / above[j] : 0.0;
        }
    }
    return true;
}

// Changes of speed in, pushes out. The first half goes down the triangle, the second half up.
static void solve_down(const OPXPhysicsWorld* world, const JointBlock* block, double* x) {
    for (int i = 0; i < block->fixed; i++) {
        const double* at = line(world, block, i);
        for (int k = 0; k < i; k++) x[i] -= at[k] * x[k];
        x[i] = at[i] > 0.0 ? x[i] / at[i] : 0.0;
    }
}

static void solve_up(const OPXPhysicsWorld* world, const JointBlock* block, double* x) {
    for (int i = block->fixed - 1; i >= 0; i--) {
        const double* at = line(world, block, i);
        x[i] = at[i] > 0.0 ? x[i] / at[i] : 0.0;
        for (int k = 0; k < i; k++) x[k] -= at[k] * x[i];
    }
}

static void solve_fixed(OPXPhysicsWorld* world, const JointBlock* block) {
    JointRow* rows = &world->work->rows[block->firstRow];
    double x[OPX_JOINT_FIXED_MAX];
    for (int i = 0; i < block->fixed; i++)
        x[i] = (double)(rows[i].wanted - speed_along(world, &rows[i])) - YIELD / (double)rows[i].mass * (double)rows[i].push;
    solve_down(world, block, x);
    solve_up(world, block, x);
    for (int i = 0; i < block->fixed; i++) {
        push_row(world, &rows[i], (float)x[i]);
        rows[i].push += (float)x[i];
    }
}

// How much a push along a free row changes its speed while the fixed rows hold: a door is harder
// to turn around its hinge than around its middle
static float give_when_held(const OPXPhysicsWorld* world, const JointBlock* block, const JointRow* row) {
    const JointRow* rows = &world->work->rows[block->firstRow];
    double g = give(world, row, row), x[OPX_JOINT_FIXED_MAX];
    for (int i = 0; i < block->fixed; i++) x[i] = give(world, &rows[i], row);
    solve_down(world, block, x);
    for (int i = 0; i < block->fixed; i++) g -= x[i] * x[i];
    return (float)g;
}

// Adds a row and starts it with last step's push
static bool add_row(OPXPhysicsWorld* world, JointRow row, int slot, float g) {
    struct OPXPhysicsWork* work = world->work;
    // Nothing to move in this direction, for example out of the screen in a 2D world
    if (!(g > 1e-9f) || !opx_physics_reserve(&work->rows, &work->rowCapacity, work->rowCount + 1, sizeof(JointRow))) return false;
    row.slot = slot;
    row.mass = 1.0f / (g + row.soft);
    row.push = fmaxf(row.least, fminf(row.most, world->joints[row.joint].pushes[slot]));
    work->rows[work->rowCount++] = row;
    return true;
}

static void add_fixed_row(OPXPhysicsWorld* world, JointRow row, int slot) {
    world->work->blocks[world->work->blockCount - 1].fixed += add_row(world, row, slot, (float)give(world, &row, &row));
}

static void add_free_row(OPXPhysicsWorld* world, JointRow row, int slot, float g) {
    world->work->blocks[world->work->blockCount - 1].free += add_row(world, row, slot, g);
}

// What a joint leaves free can have a limit, a motor and a spring
static void add_free_rows(OPXPhysicsWorld* world, const OPXJoint* j, JointRow row, float value, float dt) {
    float g = give_when_held(world, &world->work->blocks[world->work->blockCount - 1], &row);
    if (!(g > 1e-9f)) return;
    if (j->motorStrength > 0.0f) {
        JointRow motor = row;
        motor.wanted = j->motorSpeed;
        motor.most   = j->motorStrength * dt;
        motor.least  = -motor.most;
        add_free_row(world, motor, SLOT_MOTOR, g);
    }
    if (j->springFrequency > 0.0f) {
        // Written as a row that gives way, a spring cannot blow up however stiff it is
        float swing = 2.0f * PI * j->springFrequency;
        float stiffness = swing * swing / g, drag = 2.0f * j->springDamping * swing / g;
        JointRow spring = row;
        spring.soft   = 1.0f / (dt * (drag + dt * stiffness));
        spring.wanted = -(value - j->springRest) * dt * stiffness * spring.soft;
        add_free_row(world, spring, SLOT_SPRING, g);
    }
    if (j->limited) {   // last, so that it has the last word
        JointRow limit = row;
        float below = value - j->least, above = j->most - value;   // room on either side
        if (below < above) {
            // Still some room: then it may use that up in this step, but no more
            limit.wanted = -below * (below > 0.0f ? 1.0f : PULL_BACK) / dt;
            limit.least  = 0.0f;
        } else {
            limit.wanted = above * (above > 0.0f ? 1.0f : PULL_BACK) / dt;
            limit.most   = 0.0f;
        }
        if (fminf(below, above) < 0.0f) { limit.back = limit.wanted; limit.wanted = 0.0f; }
        add_free_row(world, limit, SLOT_LIMIT, g);
    }
}

// The two halves of setting up a joint. First `fixed`, for all joints of a group; then, when those
// are factorized, what is left free.
static void start_joint(OPXPhysicsWorld* world, uint32_t id, float dt, bool fixed) {
    const OPXJoint* j = &world->joints[id];
    const OPXRigidBody *a = &world->bodies[j->bodyA], *b = &world->bodies[j->bodyB];
    Vec3 armA = quat_rotate(a->rotation, j->anchorA), armB = quat_rotate(b->rotation, j->anchorB);
    Vec3 apart = vec3_sub(vec3_add(b->position, armB), vec3_add(a->position, armA));
    if (!isfinite(vec3_dot(apart, apart))) return;   // a body with broken numbers must not spread them
    float back = PULL_BACK / dt;
    JointRow row = {.a = j->bodyA, .b = j->bodyB, .joint = id, .least = -INFINITY, .most = INFINITY};
    Vec3 axis = quat_rotate(a->rotation, j->axisA), side = quat_rotate(a->rotation, j->sideA);
    const Vec3 sides[2] = {side, vec3_cross(axis, side)};
    int slot = 0;

    if (j->type == OPX_JOINT_DISTANCE) {
        float length = vec3_len(apart);
        row.direction = length > 1e-6f ? vec3_scale(apart, 1.0f / length) : vec3(0, 1, 0);
        row.turnA = vec3_cross(armA, row.direction);
        row.turnB = vec3_cross(armB, row.direction);
        bool rod = j->limited && j->least == j->most;
        row.back = rod ? -back * (length - j->least) : 0.0f;
        if (rod && fixed) add_fixed_row(world, row, slot);
        if (!rod && !fixed) add_free_rows(world, j, row, length, dt);
        return;
    }
    if (j->type == OPX_JOINT_SLIDER) armA = vec3_add(armA, apart);   // the arm of A reaches to where B is now
    if (!fixed) {
        if (j->type == OPX_JOINT_HINGE) {
            row.turnA = row.turnB = axis;
            add_free_rows(world, j, row, opx_joint_value(world, id), dt);
        } else if (j->type == OPX_JOINT_SLIDER) {
            row.direction = axis;
            row.turnA = vec3_cross(armA, axis);
            row.turnB = vec3_cross(armB, axis);
            add_free_rows(world, j, row, vec3_dot(apart, axis), dt);
        }
        return;
    }

    // The two points stay together; those of a slider only sideways
    for (int k = 0; k < (j->type == OPX_JOINT_SLIDER ? 2 : 3); k++) {
        JointRow r = row;
        if (j->type == OPX_JOINT_SLIDER) r.direction = sides[k];
        else r.direction.v[k] = 1.0f;
        r.turnA  = vec3_cross(armA, r.direction);
        r.turnB  = vec3_cross(armB, r.direction);
        r.back = -back * vec3_dot(apart, r.direction);
        add_fixed_row(world, r, slot++);
    }
    if (j->type == OPX_JOINT_HINGE) {           // no turning, except around the axis
        Vec3 error = vec3_cross(quat_rotate(b->rotation, j->axisB), axis);
        for (int k = 0; k < 2; k++) {
            JointRow r = row;
            r.turnA  = r.turnB = sides[k];
            r.back = back * vec3_dot(error, sides[k]);
            add_fixed_row(world, r, slot++);
        }
    } else if (j->type != OPX_JOINT_BALL) {     // no turning at all
        Vec3 error = turned(j, a, b);
        for (int k = 0; k < 3; k++) {
            JointRow r = row;
            r.turnA.v[k] = r.turnB.v[k] = 1.0f;
            r.back = -back * error.v[k];
            add_fixed_row(world, r, slot++);
        }
    }
}

// Lists the joint and what hangs on it, as far as it fits in one block. Static bodies do not pass
// anything on, so two things hanging from the same ceiling are two groups.
static uint32_t gather(OPXPhysicsWorld* world, uint32_t first) {
    uint32_t *group = world->work->group, count = 0;
    group[count++] = first;
    world->joints[first].gathered = true;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t bodies[2] = {world->joints[group[i]].bodyA, world->joints[group[i]].bodyB};
        for (int side = 0; side < 2; side++) {
            if (world->bodies[bodies[side]].isStatic) continue;
            for (uint32_t id = world->bodies[bodies[side]].firstJoint; id != OPX_INVALID_BODY;) {
                OPXJoint* j = &world->joints[id];
                if (!j->gathered) {
                    if ((count + 1) * 6 > OPX_JOINT_FIXED_MAX) return count;   // a weld has 6 rows
                    j->gathered = true;
                    group[count++] = id;
                }
                id = *next_of(j, bodies[side]);
            }
        }
    }
    return count;
}

// A heavy ball at the end of a chain pulls every link straight, like a plumb line. A light link
// answers so quickly that a whole step of that pull throws it past the middle, further each time,
// until the chain flies apart. So the link is made as hard to turn as the pull makes it: that is
// what it would feel like at the end of the step (this is called geometric stiffness).
static void hold_steady(Solver* s, Vec3 arm, Vec3 force, float dt) {
    float length = vec3_len(arm), pull = length > 1e-6f ? vec3_dot(arm, force) : 0.0f;
    if (!(pull > 0.0f)) return;
    Vec3 along = vec3_scale(arm, 1.0f / length);
    Vec3 side = sideways(along);
    const Vec3 around[2] = {side, vec3_cross(along, side)};   // turning around the arm itself stays easy
    for (int i = 0; i < 2; i++) {
        float extra = pull * dt * dt;
        Vec3 turn = opx_turn_by(s, around[i]);
        Vec3 less = vec3_scale(turn, extra / (1.0f + extra * vec3_dot(around[i], turn)));
        for (int k = 0; k < 3; k++) s->invInertia[k] = vec3_sub(s->invInertia[k], vec3_scale(less, turn.v[k]));
    }
}

void opx_joints_start(OPXPhysicsWorld* world, float dt) {
    struct OPXPhysicsWork* work = world->work;
    work->rowCount = work->blockCount = work->factorCount = 0;
    if (!opx_physics_reserve(&work->group, &work->groupCapacity, OPX_JOINT_FIXED_MAX, sizeof(uint32_t))) return;
    for (uint32_t i = 0; i < world->jointCount; i++) {
        OPXJoint* j = &world->joints[i];
        j->gathered = !j->active || (!opx_body_awake(&world->bodies[j->bodyA]) && !opx_body_awake(&world->bodies[j->bodyB]));
    }
    for (uint32_t i = 0; i < world->jointCount; i++) {
        OPXJoint* j = &world->joints[i];
        if (j->gathered) continue;
        hold_steady(&work->solvers[j->bodyA], quat_rotate(world->bodies[j->bodyA].rotation, j->anchorA), vec3_scale(j->held, -1.0f), dt);
        hold_steady(&work->solvers[j->bodyB], quat_rotate(world->bodies[j->bodyB].rotation, j->anchorB), j->held, dt);
        j->held = vec3_zero();   // counted anew in opx_joints_finish
    }
    for (uint32_t i = 0; i < world->jointCount; i++) {
        if (world->joints[i].gathered) continue;
        uint32_t count = gather(world, i);
        if (!opx_physics_reserve(&work->blocks, &work->blockCapacity, work->blockCount + 1, sizeof(JointBlock))) return;
        JointBlock* block = &work->blocks[work->blockCount++];
        *block = (JointBlock){.firstRow = work->rowCount};
        for (uint32_t k = 0; k < count; k++) start_joint(world, work->group[k], dt, true);
        if (!factorize(world, block)) { work->rowCount = block->firstRow; work->blockCount--; return; }
        for (uint32_t k = 0; k < count; k++) start_joint(world, work->group[k], dt, false);
    }
    for (uint32_t i = 0; i < work->rowCount; i++) push_row(world, &work->rows[i], work->rows[i].push);
}

void opx_joints_solve(OPXPhysicsWorld* world) {
    const struct OPXPhysicsWork* work = world->work;
    for (uint32_t i = 0; i < work->blockCount; i++) {
        const JointBlock* block = &work->blocks[i];
        solve_fixed(world, block);
        for (int k = 0; k < block->free; k++) {
            JointRow* r = &work->rows[block->firstRow + (uint32_t)(block->fixed + k)];
            float total = r->push + (r->wanted - speed_along(world, r) - r->soft * r->push) * r->mass;
            total = fmaxf(r->least, fminf(r->most, total));
            if (total == r->push) continue;
            push_row(world, r, total - r->push);
            r->push = total;
            solve_fixed(world, block);   // which the push has disturbed
        }
    }
}

// From here on the rows also ask for the speed that puts errors right. False if there is nothing to
// put right.
bool opx_joints_pull_back(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    bool any = false;
    for (uint32_t i = 0; i < work->rowCount; i++) {
        JointRow* r = &work->rows[i];
        any |= fabsf(r->back) > 1e-4f;
        r->wanted += r->back;
    }
    return any;
}

void opx_joints_finish(OPXPhysicsWorld* world, float dt) {
    const struct OPXPhysicsWork* work = world->work;
    for (uint32_t i = 0; i < work->rowCount; i++)
        memset(world->joints[work->rows[i].joint].pushes, 0, sizeof(world->joints[0].pushes));
    for (uint32_t i = 0; i < work->rowCount; i++) {
        OPXJoint* j = &world->joints[work->rows[i].joint];
        j->pushes[work->rows[i].slot] = work->rows[i].push;
        j->held = vec3_add(j->held, vec3_scale(work->rows[i].direction, work->rows[i].push / dt));
    }
    for (uint32_t i = 0; i < work->rowCount; i++) {
        const OPXJoint* j = opx_joint_get(world, work->rows[i].joint);
        if (j && j->breakForce > 0.0f && vec3_len(j->held) > j->breakForce) opx_joint_remove(world, work->rows[i].joint);
    }
}
