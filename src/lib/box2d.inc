/* Box2D 2.3.2 as C. Generated from the C++ source that LÖVE 11.5 ships (src/libraries/Box2D) with tools/cxx2c.py; do not edit by hand.
 *
 * Copyright (c) 2006-2013 Erin Catto http://www.box2d.org
 *
 * This software is provided 'as-is', without any express or implied warranty. In no event will the authors be held liable for any damages
 * arising from the use of this software. Permission is granted to anyone to use this software for any purpose, including commercial
 * applications, and to alter it and redistribute it freely, subject to the following restrictions:
 * 1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this
 *    software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 * This is an altered version: it was translated to C. */

typedef struct b2BlockAllocator b2BlockAllocator;
typedef struct b2Vec2 b2Vec2;
typedef struct b2Vec3 b2Vec3;
typedef struct b2Mat22 b2Mat22;
typedef struct b2Mat33 b2Mat33;
typedef struct b2Rot b2Rot;
typedef struct b2Transform b2Transform;
typedef struct b2Sweep b2Sweep;
typedef struct b2ContactFeature b2ContactFeature;
typedef union b2ContactID b2ContactID;
typedef struct b2ManifoldPoint b2ManifoldPoint;
typedef struct b2Manifold b2Manifold;
typedef struct b2WorldManifold b2WorldManifold;
typedef struct b2ClipVertex b2ClipVertex;
typedef struct b2RayCastInput b2RayCastInput;
typedef struct b2RayCastOutput b2RayCastOutput;
typedef struct b2AABB b2AABB;
typedef struct b2MassData b2MassData;
typedef struct b2Shape b2Shape;
typedef struct b2ChainShape b2ChainShape;
typedef struct b2EdgeShape b2EdgeShape;
typedef struct b2CircleShape b2CircleShape;
typedef struct b2PolygonShape b2PolygonShape;
typedef struct b2GrowableStack b2GrowableStack;
typedef struct b2TreeNode b2TreeNode;
typedef struct b2DynamicTree b2DynamicTree;
typedef struct b2Pair b2Pair;
typedef struct b2BroadPhase b2BroadPhase;
typedef struct b2EPAxis b2EPAxis;
typedef struct b2TempPolygon b2TempPolygon;
typedef struct b2ReferenceFace b2ReferenceFace;
typedef struct b2EPCollider b2EPCollider;
typedef struct b2DistanceProxy b2DistanceProxy;
typedef struct b2SimplexCache b2SimplexCache;
typedef struct b2DistanceInput b2DistanceInput;
typedef struct b2DistanceOutput b2DistanceOutput;
typedef struct b2SimplexVertex b2SimplexVertex;
typedef struct b2Simplex b2Simplex;
typedef struct b2TOIInput b2TOIInput;
typedef struct b2TOIOutput b2TOIOutput;
typedef struct b2Timer b2Timer;
typedef struct b2SeparationFunction b2SeparationFunction;
typedef struct b2Chunk b2Chunk;
typedef struct b2Block b2Block;
typedef struct b2StackEntry b2StackEntry;
typedef struct b2StackAllocator b2StackAllocator;
typedef struct b2BodyDef b2BodyDef;
typedef struct b2Body b2Body;
typedef struct b2Filter b2Filter;
typedef struct b2FixtureDef b2FixtureDef;
typedef struct b2FixtureProxy b2FixtureProxy;
typedef struct b2Fixture b2Fixture;
typedef struct b2ContactRegister b2ContactRegister;
typedef struct b2ContactEdge b2ContactEdge;
typedef struct b2Contact b2Contact;
typedef struct b2ChainAndCircleContact b2ChainAndCircleContact;
typedef struct b2ChainAndPolygonContact b2ChainAndPolygonContact;
typedef struct b2CircleContact b2CircleContact;
typedef struct b2DestructionListener b2DestructionListener;
typedef struct b2ContactFilter b2ContactFilter;
typedef struct b2ContactImpulse b2ContactImpulse;
typedef struct b2ContactListener b2ContactListener;
typedef struct b2QueryCallback b2QueryCallback;
typedef struct b2RayCastCallback b2RayCastCallback;
typedef struct b2PolygonAndCircleContact b2PolygonAndCircleContact;
typedef struct b2PolygonContact b2PolygonContact;
typedef struct b2EdgeAndCircleContact b2EdgeAndCircleContact;
typedef struct b2EdgeAndPolygonContact b2EdgeAndPolygonContact;
typedef struct b2Profile b2Profile;
typedef struct b2TimeStep b2TimeStep;
typedef struct b2Position b2Position;
typedef struct b2Velocity b2Velocity;
typedef struct b2SolverData b2SolverData;
typedef struct b2VelocityConstraintPoint b2VelocityConstraintPoint;
typedef struct b2ContactVelocityConstraint b2ContactVelocityConstraint;
typedef struct b2ContactSolverDef b2ContactSolverDef;
typedef struct b2ContactSolver b2ContactSolver;
typedef struct b2ContactManager b2ContactManager;
typedef struct b2World b2World;
typedef struct b2ContactPositionConstraint b2ContactPositionConstraint;
typedef struct b2PositionSolverManifold b2PositionSolverManifold;
typedef struct b2Jacobian b2Jacobian;
typedef struct b2JointEdge b2JointEdge;
typedef struct b2JointDef b2JointDef;
typedef struct b2Joint b2Joint;
typedef struct b2DistanceJointDef b2DistanceJointDef;
typedef struct b2DistanceJoint b2DistanceJoint;
typedef struct b2FrictionJointDef b2FrictionJointDef;
typedef struct b2FrictionJoint b2FrictionJoint;
typedef struct b2GearJointDef b2GearJointDef;
typedef struct b2GearJoint b2GearJoint;
typedef struct b2RevoluteJointDef b2RevoluteJointDef;
typedef struct b2RevoluteJoint b2RevoluteJoint;
typedef struct b2PrismaticJointDef b2PrismaticJointDef;
typedef struct b2PrismaticJoint b2PrismaticJoint;
typedef struct b2WheelJointDef b2WheelJointDef;
typedef struct b2WheelJoint b2WheelJoint;
typedef struct b2MouseJointDef b2MouseJointDef;
typedef struct b2MouseJoint b2MouseJoint;
typedef struct b2PulleyJointDef b2PulleyJointDef;
typedef struct b2PulleyJoint b2PulleyJoint;
typedef struct b2WeldJointDef b2WeldJointDef;
typedef struct b2WeldJoint b2WeldJoint;
typedef struct b2RopeJointDef b2RopeJointDef;
typedef struct b2RopeJoint b2RopeJoint;
typedef struct b2MotorJointDef b2MotorJointDef;
typedef struct b2MotorJoint b2MotorJoint;
typedef struct b2Island b2Island;
typedef struct b2Color b2Color;
typedef struct b2WorldQueryWrapper b2WorldQueryWrapper;
typedef struct b2WorldRayCastWrapper b2WorldRayCastWrapper;
typedef struct b2Draw b2Draw;
typedef b2Contact *b2ContactCreateFcn(b2Fixture *, int32, b2Fixture *, int32, b2BlockAllocator *);
typedef void b2ContactDestroyFcn(b2Contact *, b2BlockAllocator *);
enum { b2ContactFeature_e_vertex = 0, b2ContactFeature_e_face = 1 };
enum { b2Manifold_e_circles, b2Manifold_e_faceA, b2Manifold_e_faceB };
enum { b2_nullState, b2_addState, b2_persistState, b2_removeState };
enum { b2Shape_e_circle = 0, b2Shape_e_edge = 1, b2Shape_e_polygon = 2, b2Shape_e_chain = 3, b2Shape_e_typeCount = 4 };
enum { b2BroadPhase_e_nullProxy = -1 };
enum { b2EPAxis_e_unknown, b2EPAxis_e_edgeA, b2EPAxis_e_edgeB };
enum { b2EPCollider_e_isolated, b2EPCollider_e_concave, b2EPCollider_e_convex };
enum { b2TOIOutput_e_unknown, b2TOIOutput_e_failed, b2TOIOutput_e_overlapped, b2TOIOutput_e_touching, b2TOIOutput_e_separated };
enum { b2SeparationFunction_e_points, b2SeparationFunction_e_faceA, b2SeparationFunction_e_faceB };
enum { b2_staticBody = 0, b2_kinematicBody, b2_dynamicBody };
enum { b2Body_e_islandFlag = 1, b2Body_e_awakeFlag = 2, b2Body_e_autoSleepFlag = 4, b2Body_e_bulletFlag = 8, b2Body_e_fixedRotationFlag = 16, b2Body_e_activeFlag = 32, b2Body_e_toiFlag = 64 };
enum { b2Contact_e_islandFlag = 1, b2Contact_e_touchingFlag = 2, b2Contact_e_enabledFlag = 4, b2Contact_e_filterFlag = 8, b2Contact_e_bulletHitFlag = 16, b2Contact_e_toiFlag = 32 };
enum { b2World_e_newFixture = 1, b2World_e_locked = 2, b2World_e_clearForces = 4 };
enum { e_unknownJoint, e_revoluteJoint, e_prismaticJoint, e_distanceJoint, e_pulleyJoint, e_mouseJoint, e_gearJoint, e_wheelJoint, e_weldJoint, e_frictionJoint, e_ropeJoint, e_motorJoint };
enum { e_inactiveLimit, e_atLowerLimit, e_atUpperLimit, e_equalLimits };
enum { b2Draw_e_shapeBit = 1, b2Draw_e_jointBit = 2, b2Draw_e_aabbBit = 4, b2Draw_e_pairBit = 8, b2Draw_e_centerOfMassBit = 16 };
struct b2BlockAllocator {
    b2Chunk *m_chunks;
    int32 m_chunkCount;
    int32 m_chunkSpace;
    b2Block *m_freeLists[14];
};
struct b2Vec2 {
    float32 x;
    float32 y;
};
struct b2Vec3 {
    float32 x;
    float32 y;
    float32 z;
};
struct b2Mat22 {
    b2Vec2 ex;
    b2Vec2 ey;
};
struct b2Mat33 {
    b2Vec3 ex;
    b2Vec3 ey;
    b2Vec3 ez;
};
struct b2Rot {
    float32 s;
    float32 c;
};
struct b2Transform {
    b2Vec2 p;
    b2Rot q;
};
struct b2Sweep {
    b2Vec2 localCenter;
    b2Vec2 c0;
    b2Vec2 c;
    float32 a0;
    float32 a;
    float32 alpha0;
};
struct b2ContactFeature {
    uint8 indexA;
    uint8 indexB;
    uint8 typeA;
    uint8 typeB;
};
union b2ContactID {
    b2ContactFeature cf;
    uint32 key;
};
struct b2ManifoldPoint {
    b2Vec2 localPoint;
    float32 normalImpulse;
    float32 tangentImpulse;
    b2ContactID id;
};
struct b2Manifold {
    b2ManifoldPoint points[2];
    b2Vec2 localNormal;
    b2Vec2 localPoint;
    int32 type;
    int32 pointCount;
};
struct b2WorldManifold {
    b2Vec2 normal;
    b2Vec2 points[2];
    float32 separations[2];
};
struct b2ClipVertex {
    b2Vec2 v;
    b2ContactID id;
};
struct b2RayCastInput {
    b2Vec2 p1;
    b2Vec2 p2;
    float32 maxFraction;
};
struct b2RayCastOutput {
    b2Vec2 normal;
    float32 fraction;
};
struct b2AABB {
    b2Vec2 lowerBound;
    b2Vec2 upperBound;
};
struct b2MassData {
    float32 mass;
    b2Vec2 center;
    float32 I;
};
typedef struct {
    void (*dtor)(b2Shape *self);
    b2Shape *(*Clone)(b2Shape *self, b2BlockAllocator *allocator);
    int32 (*GetChildCount)(b2Shape *self);
    bool (*TestPoint)(b2Shape *self, b2Transform xf, b2Vec2 p);
    bool (*RayCast)(b2Shape *self, b2RayCastOutput *output, b2RayCastInput input, b2Transform transform, int32 childIndex);
    void (*ComputeAABB)(b2Shape *self, b2AABB *aabb, b2Transform xf, int32 childIndex);
    void (*ComputeMass)(b2Shape *self, b2MassData *massData, float32 density);
} b2Shape_VT;
struct b2Shape {
    const b2Shape_VT *vt;
    int32 m_type;
    float32 m_radius;
};
struct b2ChainShape {
    b2Shape base;
    b2Vec2 *m_vertices;
    int32 m_count;
    b2Vec2 m_prevVertex;
    b2Vec2 m_nextVertex;
    bool m_hasPrevVertex;
    bool m_hasNextVertex;
};
struct b2EdgeShape {
    b2Shape base;
    b2Vec2 m_vertex1;
    b2Vec2 m_vertex2;
    b2Vec2 m_vertex0;
    b2Vec2 m_vertex3;
    bool m_hasVertex0;
    bool m_hasVertex3;
};
struct b2CircleShape {
    b2Shape base;
    b2Vec2 m_p;
};
struct b2PolygonShape {
    b2Shape base;
    b2Vec2 m_centroid;
    b2Vec2 m_vertices[8];
    b2Vec2 m_normals[8];
    int32 m_count;
};
struct b2GrowableStack {
    int *m_stack;
    int m_array[256];
    int32 m_count;
    int32 m_capacity;
};
struct b2TreeNode {
    b2AABB aabb;
    void *userData;
    union {
        int32 parent;
        int32 next;
    };
    int32 child1;
    int32 child2;
    int32 height;
};
struct b2DynamicTree {
    int32 m_root;
    b2TreeNode *m_nodes;
    int32 m_nodeCount;
    int32 m_nodeCapacity;
    int32 m_freeList;
    uint32 m_path;
    int32 m_insertionCount;
};
struct b2Pair {
    int32 proxyIdA;
    int32 proxyIdB;
};
struct b2BroadPhase {
    b2DynamicTree m_tree;
    int32 m_proxyCount;
    int32 *m_moveBuffer;
    int32 m_moveCapacity;
    int32 m_moveCount;
    b2Pair *m_pairBuffer;
    int32 m_pairCapacity;
    int32 m_pairCount;
    int32 m_queryProxyId;
};
struct b2EPAxis {
    int32 type;
    int32 index;
    float32 separation;
};
struct b2TempPolygon {
    b2Vec2 vertices[8];
    b2Vec2 normals[8];
    int32 count;
};
struct b2ReferenceFace {
    int32 i1;
    int32 i2;
    b2Vec2 v1;
    b2Vec2 v2;
    b2Vec2 normal;
    b2Vec2 sideNormal1;
    float32 sideOffset1;
    b2Vec2 sideNormal2;
    float32 sideOffset2;
};
struct b2EPCollider {
    b2TempPolygon m_polygonB;
    b2Transform m_xf;
    b2Vec2 m_centroidB;
    b2Vec2 m_v0;
    b2Vec2 m_v1;
    b2Vec2 m_v2;
    b2Vec2 m_v3;
    b2Vec2 m_normal0;
    b2Vec2 m_normal1;
    b2Vec2 m_normal2;
    b2Vec2 m_normal;
    int32 m_type1;
    int32 m_type2;
    b2Vec2 m_lowerLimit;
    b2Vec2 m_upperLimit;
    float32 m_radius;
    bool m_front;
};
struct b2DistanceProxy {
    b2Vec2 m_buffer[2];
    b2Vec2 *m_vertices;
    int32 m_count;
    float32 m_radius;
};
struct b2SimplexCache {
    float32 metric;
    uint16 count;
    uint8 indexA[3];
    uint8 indexB[3];
};
struct b2DistanceInput {
    b2DistanceProxy proxyA;
    b2DistanceProxy proxyB;
    b2Transform transformA;
    b2Transform transformB;
    bool useRadii;
};
struct b2DistanceOutput {
    b2Vec2 pointA;
    b2Vec2 pointB;
    float32 distance;
    int32 iterations;
};
struct b2SimplexVertex {
    b2Vec2 wA;
    b2Vec2 wB;
    b2Vec2 w;
    float32 a;
    int32 indexA;
    int32 indexB;
};
struct b2Simplex {
    b2SimplexVertex m_v1;
    b2SimplexVertex m_v2;
    b2SimplexVertex m_v3;
    int32 m_count;
};
struct b2TOIInput {
    b2DistanceProxy proxyA;
    b2DistanceProxy proxyB;
    b2Sweep sweepA;
    b2Sweep sweepB;
    float32 tMax;
};
struct b2TOIOutput {
    int32 state;
    float32 t;
};
struct b2Timer {
    unsigned long m_start_sec;
    unsigned long m_start_usec;
};
struct b2SeparationFunction {
    b2DistanceProxy *m_proxyA;
    b2DistanceProxy *m_proxyB;
    b2Sweep m_sweepA;
    b2Sweep m_sweepB;
    int32 m_type;
    b2Vec2 m_localPoint;
    b2Vec2 m_axis;
};
struct b2Chunk {
    int32 blockSize;
    b2Block *blocks;
};
struct b2Block {
    b2Block *next;
};
struct b2StackEntry {
    char *data;
    int32 size;
    bool usedMalloc;
};
struct b2StackAllocator {
    char m_data[102400];
    int32 m_index;
    int32 m_allocation;
    int32 m_maxAllocation;
    b2StackEntry m_entries[32];
    int32 m_entryCount;
};
struct b2BodyDef {
    int32 type;
    b2Vec2 position;
    float32 angle;
    b2Vec2 linearVelocity;
    float32 angularVelocity;
    float32 linearDamping;
    float32 angularDamping;
    bool allowSleep;
    bool awake;
    bool fixedRotation;
    bool bullet;
    bool active;
    void *userData;
    float32 gravityScale;
};
struct b2Body {
    int32 m_type;
    uint16 m_flags;
    int32 m_islandIndex;
    b2Transform m_xf;
    b2Sweep m_sweep;
    b2Vec2 m_linearVelocity;
    float32 m_angularVelocity;
    b2Vec2 m_force;
    float32 m_torque;
    b2World *m_world;
    b2Body *m_prev;
    b2Body *m_next;
    b2Fixture *m_fixtureList;
    int32 m_fixtureCount;
    b2JointEdge *m_jointList;
    b2ContactEdge *m_contactList;
    float32 m_mass;
    float32 m_invMass;
    float32 m_I;
    float32 m_invI;
    float32 m_linearDamping;
    float32 m_angularDamping;
    float32 m_gravityScale;
    float32 m_sleepTime;
    void *m_userData;
};
struct b2Filter {
    uint16 categoryBits;
    uint16 maskBits;
    int16 groupIndex;
};
struct b2FixtureDef {
    b2Shape *shape;
    void *userData;
    float32 friction;
    float32 restitution;
    float32 density;
    bool isSensor;
    b2Filter filter;
};
struct b2FixtureProxy {
    b2AABB aabb;
    b2Fixture *fixture;
    int32 childIndex;
    int32 proxyId;
};
struct b2Fixture {
    float32 m_density;
    b2Fixture *m_next;
    b2Body *m_body;
    b2Shape *m_shape;
    float32 m_friction;
    float32 m_restitution;
    b2FixtureProxy *m_proxies;
    int32 m_proxyCount;
    b2Filter m_filter;
    bool m_isSensor;
    void *m_userData;
};
struct b2ContactRegister {
    b2ContactCreateFcn *createFcn;
    b2ContactDestroyFcn *destroyFcn;
    bool primary;
};
struct b2ContactEdge {
    b2Body *other;
    b2Contact *contact;
    b2ContactEdge *prev;
    b2ContactEdge *next;
};
typedef struct {
    void (*Evaluate)(b2Contact *self, b2Manifold *manifold, b2Transform xfA, b2Transform xfB);
    void (*dtor)(b2Contact *self);
} b2Contact_VT;
struct b2Contact {
    const b2Contact_VT *vt;
    uint32 m_flags;
    b2Contact *m_prev;
    b2Contact *m_next;
    b2ContactEdge m_nodeA;
    b2ContactEdge m_nodeB;
    b2Fixture *m_fixtureA;
    b2Fixture *m_fixtureB;
    int32 m_indexA;
    int32 m_indexB;
    b2Manifold m_manifold;
    int32 m_toiCount;
    float32 m_toi;
    float32 m_friction;
    float32 m_restitution;
    float32 m_tangentSpeed;
};
struct b2ChainAndCircleContact {
    b2Contact base;
};
struct b2ChainAndPolygonContact {
    b2Contact base;
};
struct b2CircleContact {
    b2Contact base;
};
typedef struct {
    void (*dtor)(b2DestructionListener *self);
    void (*SayGoodbye)(b2DestructionListener *self, b2Joint *joint);
    void (*SayGoodbye_2)(b2DestructionListener *self, b2Fixture *fixture);
} b2DestructionListener_VT;
struct b2DestructionListener {
    const b2DestructionListener_VT *vt;
};
typedef struct {
    void (*dtor)(b2ContactFilter *self);
    bool (*ShouldCollide)(b2ContactFilter *self, b2Fixture *fixtureA, b2Fixture *fixtureB);
} b2ContactFilter_VT;
struct b2ContactFilter {
    const b2ContactFilter_VT *vt;
};
struct b2ContactImpulse {
    float32 normalImpulses[2];
    float32 tangentImpulses[2];
    int32 count;
};
typedef struct {
    void (*dtor)(b2ContactListener *self);
    void (*BeginContact)(b2ContactListener *self, b2Contact *contact);
    void (*EndContact)(b2ContactListener *self, b2Contact *contact);
    void (*PreSolve)(b2ContactListener *self, b2Contact *contact, b2Manifold *oldManifold);
    void (*PostSolve)(b2ContactListener *self, b2Contact *contact, b2ContactImpulse *impulse);
} b2ContactListener_VT;
struct b2ContactListener {
    const b2ContactListener_VT *vt;
};
typedef struct {
    void (*dtor)(b2QueryCallback *self);
    bool (*ReportFixture)(b2QueryCallback *self, b2Fixture *fixture);
} b2QueryCallback_VT;
struct b2QueryCallback {
    const b2QueryCallback_VT *vt;
};
typedef struct {
    void (*dtor)(b2RayCastCallback *self);
    float32 (*ReportFixture)(b2RayCastCallback *self, b2Fixture *fixture, b2Vec2 point, b2Vec2 normal, float32 fraction);
} b2RayCastCallback_VT;
struct b2RayCastCallback {
    const b2RayCastCallback_VT *vt;
};
struct b2PolygonAndCircleContact {
    b2Contact base;
};
struct b2PolygonContact {
    b2Contact base;
};
struct b2EdgeAndCircleContact {
    b2Contact base;
};
struct b2EdgeAndPolygonContact {
    b2Contact base;
};
struct b2Profile {
    float32 step;
    float32 collide;
    float32 solve;
    float32 solveInit;
    float32 solveVelocity;
    float32 solvePosition;
    float32 broadphase;
    float32 solveTOI;
};
struct b2TimeStep {
    float32 dt;
    float32 inv_dt;
    float32 dtRatio;
    int32 velocityIterations;
    int32 positionIterations;
    bool warmStarting;
};
struct b2Position {
    b2Vec2 c;
    float32 a;
};
struct b2Velocity {
    b2Vec2 v;
    float32 w;
};
struct b2SolverData {
    b2TimeStep step;
    b2Position *positions;
    b2Velocity *velocities;
};
struct b2VelocityConstraintPoint {
    b2Vec2 rA;
    b2Vec2 rB;
    float32 normalImpulse;
    float32 tangentImpulse;
    float32 normalMass;
    float32 tangentMass;
    float32 velocityBias;
};
struct b2ContactVelocityConstraint {
    b2VelocityConstraintPoint points[2];
    b2Vec2 normal;
    b2Mat22 normalMass;
    b2Mat22 K;
    int32 indexA;
    int32 indexB;
    float32 invMassA;
    float32 invMassB;
    float32 invIA;
    float32 invIB;
    float32 friction;
    float32 restitution;
    float32 tangentSpeed;
    int32 pointCount;
    int32 contactIndex;
};
struct b2ContactSolverDef {
    b2TimeStep step;
    b2Contact **contacts;
    int32 count;
    b2Position *positions;
    b2Velocity *velocities;
    b2StackAllocator *allocator;
};
struct b2ContactSolver {
    b2TimeStep m_step;
    b2Position *m_positions;
    b2Velocity *m_velocities;
    b2StackAllocator *m_allocator;
    b2ContactPositionConstraint *m_positionConstraints;
    b2ContactVelocityConstraint *m_velocityConstraints;
    b2Contact **m_contacts;
    int m_count;
};
struct b2ContactManager {
    b2BroadPhase m_broadPhase;
    b2Contact *m_contactList;
    int32 m_contactCount;
    b2ContactFilter *m_contactFilter;
    b2ContactListener *m_contactListener;
    b2BlockAllocator *m_allocator;
};
struct b2World {
    b2BlockAllocator m_blockAllocator;
    b2StackAllocator m_stackAllocator;
    int32 m_flags;
    b2ContactManager m_contactManager;
    b2Body *m_bodyList;
    b2Joint *m_jointList;
    int32 m_bodyCount;
    int32 m_jointCount;
    b2Vec2 m_gravity;
    bool m_allowSleep;
    b2DestructionListener *m_destructionListener;
    b2Draw *g_debugDraw;
    float32 m_inv_dt0;
    bool m_warmStarting;
    bool m_continuousPhysics;
    bool m_subStepping;
    bool m_stepComplete;
    b2Profile m_profile;
};
struct b2ContactPositionConstraint {
    b2Vec2 localPoints[2];
    b2Vec2 localNormal;
    b2Vec2 localPoint;
    int32 indexA;
    int32 indexB;
    float32 invMassA;
    float32 invMassB;
    b2Vec2 localCenterA;
    b2Vec2 localCenterB;
    float32 invIA;
    float32 invIB;
    int32 type;
    float32 radiusA;
    float32 radiusB;
    int32 pointCount;
};
struct b2PositionSolverManifold {
    b2Vec2 normal;
    b2Vec2 point;
    float32 separation;
};
struct b2Jacobian {
    b2Vec2 linear;
    float32 angularA;
    float32 angularB;
};
struct b2JointEdge {
    b2Body *other;
    b2Joint *joint;
    b2JointEdge *prev;
    b2JointEdge *next;
};
struct b2JointDef {
    int32 type;
    void *userData;
    b2Body *bodyA;
    b2Body *bodyB;
    bool collideConnected;
};
typedef struct {
    b2Vec2 (*GetAnchorA)(b2Joint *self);
    b2Vec2 (*GetAnchorB)(b2Joint *self);
    b2Vec2 (*GetReactionForce)(b2Joint *self, float32 inv_dt);
    float32 (*GetReactionTorque)(b2Joint *self, float32 inv_dt);
    void (*Dump)(b2Joint *self);
    void (*ShiftOrigin)(b2Joint *self, b2Vec2 newOrigin);
    void (*dtor)(b2Joint *self);
    void (*InitVelocityConstraints)(b2Joint *self, b2SolverData *data);
    void (*SolveVelocityConstraints)(b2Joint *self, b2SolverData *data);
    bool (*SolvePositionConstraints)(b2Joint *self, b2SolverData *data);
} b2Joint_VT;
struct b2Joint {
    const b2Joint_VT *vt;
    int32 m_type;
    b2Joint *m_prev;
    b2Joint *m_next;
    b2JointEdge m_edgeA;
    b2JointEdge m_edgeB;
    b2Body *m_bodyA;
    b2Body *m_bodyB;
    int32 m_index;
    bool m_islandFlag;
    bool m_collideConnected;
    void *m_userData;
};
struct b2DistanceJointDef {
    b2JointDef base;
    b2Vec2 localAnchorA;
    b2Vec2 localAnchorB;
    float32 length;
    float32 frequencyHz;
    float32 dampingRatio;
};
struct b2DistanceJoint {
    b2Joint base;
    float32 m_frequencyHz;
    float32 m_dampingRatio;
    float32 m_bias;
    b2Vec2 m_localAnchorA;
    b2Vec2 m_localAnchorB;
    float32 m_gamma;
    float32 m_impulse;
    float32 m_length;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_u;
    b2Vec2 m_rA;
    b2Vec2 m_rB;
    b2Vec2 m_localCenterA;
    b2Vec2 m_localCenterB;
    float32 m_invMassA;
    float32 m_invMassB;
    float32 m_invIA;
    float32 m_invIB;
    float32 m_mass;
};
struct b2FrictionJointDef {
    b2JointDef base;
    b2Vec2 localAnchorA;
    b2Vec2 localAnchorB;
    float32 maxForce;
    float32 maxTorque;
};
struct b2FrictionJoint {
    b2Joint base;
    b2Vec2 m_localAnchorA;
    b2Vec2 m_localAnchorB;
    b2Vec2 m_linearImpulse;
    float32 m_angularImpulse;
    float32 m_maxForce;
    float32 m_maxTorque;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_rA;
    b2Vec2 m_rB;
    b2Vec2 m_localCenterA;
    b2Vec2 m_localCenterB;
    float32 m_invMassA;
    float32 m_invMassB;
    float32 m_invIA;
    float32 m_invIB;
    b2Mat22 m_linearMass;
    float32 m_angularMass;
};
struct b2GearJointDef {
    b2JointDef base;
    b2Joint *joint1;
    b2Joint *joint2;
    float32 ratio;
};
struct b2GearJoint {
    b2Joint base;
    b2Joint *m_joint1;
    b2Joint *m_joint2;
    int32 m_typeA;
    int32 m_typeB;
    b2Body *m_bodyC;
    b2Body *m_bodyD;
    b2Vec2 m_localAnchorA;
    b2Vec2 m_localAnchorB;
    b2Vec2 m_localAnchorC;
    b2Vec2 m_localAnchorD;
    b2Vec2 m_localAxisC;
    b2Vec2 m_localAxisD;
    float32 m_referenceAngleA;
    float32 m_referenceAngleB;
    float32 m_constant;
    float32 m_ratio;
    float32 m_impulse;
    int32 m_indexA;
    int32 m_indexB;
    int32 m_indexC;
    int32 m_indexD;
    b2Vec2 m_lcA;
    b2Vec2 m_lcB;
    b2Vec2 m_lcC;
    b2Vec2 m_lcD;
    float32 m_mA;
    float32 m_mB;
    float32 m_mC;
    float32 m_mD;
    float32 m_iA;
    float32 m_iB;
    float32 m_iC;
    float32 m_iD;
    b2Vec2 m_JvAC;
    b2Vec2 m_JvBD;
    float32 m_JwA;
    float32 m_JwB;
    float32 m_JwC;
    float32 m_JwD;
    float32 m_mass;
};
struct b2RevoluteJointDef {
    b2JointDef base;
    b2Vec2 localAnchorA;
    b2Vec2 localAnchorB;
    float32 referenceAngle;
    bool enableLimit;
    float32 lowerAngle;
    float32 upperAngle;
    bool enableMotor;
    float32 motorSpeed;
    float32 maxMotorTorque;
};
struct b2RevoluteJoint {
    b2Joint base;
    b2Vec2 m_localAnchorA;
    b2Vec2 m_localAnchorB;
    b2Vec3 m_impulse;
    float32 m_motorImpulse;
    bool m_enableMotor;
    float32 m_maxMotorTorque;
    float32 m_motorSpeed;
    bool m_enableLimit;
    float32 m_referenceAngle;
    float32 m_lowerAngle;
    float32 m_upperAngle;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_rA;
    b2Vec2 m_rB;
    b2Vec2 m_localCenterA;
    b2Vec2 m_localCenterB;
    float32 m_invMassA;
    float32 m_invMassB;
    float32 m_invIA;
    float32 m_invIB;
    b2Mat33 m_mass;
    float32 m_motorMass;
    int32 m_limitState;
};
struct b2PrismaticJointDef {
    b2JointDef base;
    b2Vec2 localAnchorA;
    b2Vec2 localAnchorB;
    b2Vec2 localAxisA;
    float32 referenceAngle;
    bool enableLimit;
    float32 lowerTranslation;
    float32 upperTranslation;
    bool enableMotor;
    float32 maxMotorForce;
    float32 motorSpeed;
};
struct b2PrismaticJoint {
    b2Joint base;
    b2Vec2 m_localAnchorA;
    b2Vec2 m_localAnchorB;
    b2Vec2 m_localXAxisA;
    b2Vec2 m_localYAxisA;
    float32 m_referenceAngle;
    b2Vec3 m_impulse;
    float32 m_motorImpulse;
    float32 m_lowerTranslation;
    float32 m_upperTranslation;
    float32 m_maxMotorForce;
    float32 m_motorSpeed;
    bool m_enableLimit;
    bool m_enableMotor;
    int32 m_limitState;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_localCenterA;
    b2Vec2 m_localCenterB;
    float32 m_invMassA;
    float32 m_invMassB;
    float32 m_invIA;
    float32 m_invIB;
    b2Vec2 m_axis;
    b2Vec2 m_perp;
    float32 m_s1;
    float32 m_s2;
    float32 m_a1;
    float32 m_a2;
    b2Mat33 m_K;
    float32 m_motorMass;
};
struct b2WheelJointDef {
    b2JointDef base;
    b2Vec2 localAnchorA;
    b2Vec2 localAnchorB;
    b2Vec2 localAxisA;
    bool enableMotor;
    float32 maxMotorTorque;
    float32 motorSpeed;
    float32 frequencyHz;
    float32 dampingRatio;
};
struct b2WheelJoint {
    b2Joint base;
    float32 m_frequencyHz;
    float32 m_dampingRatio;
    b2Vec2 m_localAnchorA;
    b2Vec2 m_localAnchorB;
    b2Vec2 m_localXAxisA;
    b2Vec2 m_localYAxisA;
    float32 m_impulse;
    float32 m_motorImpulse;
    float32 m_springImpulse;
    float32 m_maxMotorTorque;
    float32 m_motorSpeed;
    bool m_enableMotor;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_localCenterA;
    b2Vec2 m_localCenterB;
    float32 m_invMassA;
    float32 m_invMassB;
    float32 m_invIA;
    float32 m_invIB;
    b2Vec2 m_ax;
    b2Vec2 m_ay;
    float32 m_sAx;
    float32 m_sBx;
    float32 m_sAy;
    float32 m_sBy;
    float32 m_mass;
    float32 m_motorMass;
    float32 m_springMass;
    float32 m_bias;
    float32 m_gamma;
};
struct b2MouseJointDef {
    b2JointDef base;
    b2Vec2 target;
    float32 maxForce;
    float32 frequencyHz;
    float32 dampingRatio;
};
struct b2MouseJoint {
    b2Joint base;
    b2Vec2 m_localAnchorB;
    b2Vec2 m_targetA;
    float32 m_frequencyHz;
    float32 m_dampingRatio;
    float32 m_beta;
    b2Vec2 m_impulse;
    float32 m_maxForce;
    float32 m_gamma;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_rB;
    b2Vec2 m_localCenterB;
    float32 m_invMassB;
    float32 m_invIB;
    b2Mat22 m_mass;
    b2Vec2 m_C;
};
struct b2PulleyJointDef {
    b2JointDef base;
    b2Vec2 groundAnchorA;
    b2Vec2 groundAnchorB;
    b2Vec2 localAnchorA;
    b2Vec2 localAnchorB;
    float32 lengthA;
    float32 lengthB;
    float32 ratio;
};
struct b2PulleyJoint {
    b2Joint base;
    b2Vec2 m_groundAnchorA;
    b2Vec2 m_groundAnchorB;
    float32 m_lengthA;
    float32 m_lengthB;
    b2Vec2 m_localAnchorA;
    b2Vec2 m_localAnchorB;
    float32 m_constant;
    float32 m_ratio;
    float32 m_impulse;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_uA;
    b2Vec2 m_uB;
    b2Vec2 m_rA;
    b2Vec2 m_rB;
    b2Vec2 m_localCenterA;
    b2Vec2 m_localCenterB;
    float32 m_invMassA;
    float32 m_invMassB;
    float32 m_invIA;
    float32 m_invIB;
    float32 m_mass;
};
struct b2WeldJointDef {
    b2JointDef base;
    b2Vec2 localAnchorA;
    b2Vec2 localAnchorB;
    float32 referenceAngle;
    float32 frequencyHz;
    float32 dampingRatio;
};
struct b2WeldJoint {
    b2Joint base;
    float32 m_frequencyHz;
    float32 m_dampingRatio;
    float32 m_bias;
    b2Vec2 m_localAnchorA;
    b2Vec2 m_localAnchorB;
    float32 m_referenceAngle;
    float32 m_gamma;
    b2Vec3 m_impulse;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_rA;
    b2Vec2 m_rB;
    b2Vec2 m_localCenterA;
    b2Vec2 m_localCenterB;
    float32 m_invMassA;
    float32 m_invMassB;
    float32 m_invIA;
    float32 m_invIB;
    b2Mat33 m_mass;
};
struct b2RopeJointDef {
    b2JointDef base;
    b2Vec2 localAnchorA;
    b2Vec2 localAnchorB;
    float32 maxLength;
};
struct b2RopeJoint {
    b2Joint base;
    b2Vec2 m_localAnchorA;
    b2Vec2 m_localAnchorB;
    float32 m_maxLength;
    float32 m_length;
    float32 m_impulse;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_u;
    b2Vec2 m_rA;
    b2Vec2 m_rB;
    b2Vec2 m_localCenterA;
    b2Vec2 m_localCenterB;
    float32 m_invMassA;
    float32 m_invMassB;
    float32 m_invIA;
    float32 m_invIB;
    float32 m_mass;
    int32 m_state;
};
struct b2MotorJointDef {
    b2JointDef base;
    b2Vec2 linearOffset;
    float32 angularOffset;
    float32 maxForce;
    float32 maxTorque;
    float32 correctionFactor;
};
struct b2MotorJoint {
    b2Joint base;
    b2Vec2 m_linearOffset;
    float32 m_angularOffset;
    b2Vec2 m_linearImpulse;
    float32 m_angularImpulse;
    float32 m_maxForce;
    float32 m_maxTorque;
    float32 m_correctionFactor;
    int32 m_indexA;
    int32 m_indexB;
    b2Vec2 m_rA;
    b2Vec2 m_rB;
    b2Vec2 m_localCenterA;
    b2Vec2 m_localCenterB;
    b2Vec2 m_linearError;
    float32 m_angularError;
    float32 m_invMassA;
    float32 m_invMassB;
    float32 m_invIA;
    float32 m_invIB;
    b2Mat22 m_linearMass;
    float32 m_angularMass;
};
struct b2Island {
    b2StackAllocator *m_allocator;
    b2ContactListener *m_listener;
    b2Body **m_bodies;
    b2Contact **m_contacts;
    b2Joint **m_joints;
    b2Position *m_positions;
    b2Velocity *m_velocities;
    int32 m_bodyCount;
    int32 m_jointCount;
    int32 m_contactCount;
    int32 m_bodyCapacity;
    int32 m_contactCapacity;
    int32 m_jointCapacity;
};
struct b2Color {
    float32 r;
    float32 g;
    float32 b;
    float32 a;
};
struct b2WorldQueryWrapper {
    b2BroadPhase *broadPhase;
    b2QueryCallback *callback;
};
struct b2WorldRayCastWrapper {
    b2BroadPhase *broadPhase;
    b2RayCastCallback *callback;
};

#define b2_maxManifoldPoints 2
#define b2_maxPolygonVertices 8
static bool g_blockSolve = true;
static int b2PairOrder(const void *a, const void *b) {   /* by the first, then the second proxy */
    const b2Pair *p = a, *q = b;
    if (p->proxyIdA != q->proxyIdA) return p->proxyIdA < q->proxyIdA ? -1 : 1;
    return p->proxyIdB < q->proxyIdB ? -1 : p->proxyIdB > q->proxyIdB;
}
static float b2Timer_GetMilliseconds(b2Timer *self) { (void)self; return 0.0f; }   /* the profile of a step is not measured */
static void b2Timer_Reset(b2Timer *self) { (void)self; }
#define b2Alloc malloc
#define b2Free free
#define b2Log(...) ((void)0)

static b2BlockAllocator *b2BlockAllocator_ctor(b2BlockAllocator *self);
static void b2BlockAllocator_dtor(b2BlockAllocator *self);
static void *b2BlockAllocator_Allocate(b2BlockAllocator *self, int32 size);
static void b2BlockAllocator_Free(b2BlockAllocator *self, void *p, int32 size);
static bool b2IsValid(float32 x);
static b2Vec2 *b2Vec2_ctor_2(b2Vec2 *self, float32 x, float32 y);
static void b2Vec2_SetZero(b2Vec2 *self);
static void b2Vec2_Set(b2Vec2 *self, float32 x_, float32 y_);
static b2Vec2 b2Vec2_neg(b2Vec2 *self);
static void b2Vec2_addto(b2Vec2 *self, b2Vec2 v);
static void b2Vec2_subfrom(b2Vec2 *self, b2Vec2 v);
static void b2Vec2_mulby(b2Vec2 *self, float32 a);
static float32 b2Vec2_Length(b2Vec2 *self);
static float32 b2Vec2_LengthSquared(b2Vec2 *self);
static float32 b2Vec2_Normalize(b2Vec2 *self);
static bool b2Vec2_IsValid(b2Vec2 *self);
static b2Vec3 *b2Vec3_ctor_2(b2Vec3 *self, float32 x, float32 y, float32 z);
static void b2Vec3_SetZero(b2Vec3 *self);
static void b2Vec3_Set(b2Vec3 *self, float32 x_, float32 y_, float32 z_);
static b2Vec3 b2Vec3_neg(b2Vec3 *self);
static void b2Vec3_addto(b2Vec3 *self, b2Vec3 v);
static void b2Vec3_mulby(b2Vec3 *self, float32 s);
static void b2Mat22_SetZero(b2Mat22 *self);
static b2Mat22 b2Mat22_GetInverse(b2Mat22 *self);
static b2Vec2 b2Mat22_Solve(b2Mat22 *self, b2Vec2 b);
static b2Vec3 b2Mat33_Solve33(b2Mat33 *self, b2Vec3 b);
static b2Vec2 b2Mat33_Solve22(b2Mat33 *self, b2Vec2 b);
static void b2Mat33_GetInverse22(b2Mat33 *self, b2Mat33 *M);
static void b2Mat33_GetSymInverse33(b2Mat33 *self, b2Mat33 *M);
static b2Rot *b2Rot_ctor_2(b2Rot *self, float32 angle);
static void b2Rot_Set(b2Rot *self, float32 angle);
static void b2Sweep_GetTransform(b2Sweep *self, b2Transform *xf, float32 beta);
static void b2Sweep_Advance(b2Sweep *self, float32 alpha);
static void b2Sweep_Normalize(b2Sweep *self);
static float32 b2Dot(b2Vec2 a, b2Vec2 b);
static float32 b2Cross(b2Vec2 a, b2Vec2 b);
static b2Vec2 b2Cross_2(b2Vec2 a, float32 s);
static b2Vec2 b2Cross_3(float32 s, b2Vec2 a);
static b2Vec2 b2Mul(b2Mat22 A, b2Vec2 v);
static b2Vec2 b2_add(b2Vec2 a, b2Vec2 b);
static b2Vec2 b2_sub(b2Vec2 a, b2Vec2 b);
static b2Vec2 b2_mul(float32 s, b2Vec2 a);
static float32 b2Distance(b2Vec2 a, b2Vec2 b);
static float32 b2DistanceSquared(b2Vec2 a, b2Vec2 b);
static b2Vec3 b2_mul_2(float32 s, b2Vec3 a);
static b2Vec3 b2_add_2(b2Vec3 a, b2Vec3 b);
static b2Vec3 b2_sub_2(b2Vec3 a, b2Vec3 b);
static float32 b2Dot_2(b2Vec3 a, b2Vec3 b);
static b2Vec3 b2Cross_4(b2Vec3 a, b2Vec3 b);
static b2Vec3 b2Mul_3(b2Mat33 A, b2Vec3 v);
static b2Vec2 b2Mul22(b2Mat33 A, b2Vec2 v);
static b2Rot b2MulT_3(b2Rot q, b2Rot r);
static b2Vec2 b2Mul_5(b2Rot q, b2Vec2 v);
static b2Vec2 b2MulT_4(b2Rot q, b2Vec2 v);
static b2Vec2 b2Mul_6(b2Transform T, b2Vec2 v);
static b2Vec2 b2MulT_5(b2Transform T, b2Vec2 v);
static b2Transform b2MulT_6(b2Transform A, b2Transform B);
static float b2Abs(float a);
static b2Vec2 b2Abs_4(b2Vec2 a);
static float b2Min(float a, float b);
static int b2Min_3(int a, int b);
static b2Vec2 b2Min_4(b2Vec2 a, b2Vec2 b);
static float b2Max(float a, float b);
static int b2Max_3(int a, int b);
static b2Vec2 b2Max_4(b2Vec2 a, b2Vec2 b);
static float b2Clamp(float a, float low, float high);
static void b2WorldManifold_Initialize(b2WorldManifold *self, b2Manifold *manifold, b2Transform xfA, float32 radiusA, b2Transform xfB, float32 radiusB);
static b2Vec2 b2AABB_GetCenter(b2AABB *self);
static b2Vec2 b2AABB_GetExtents(b2AABB *self);
static float32 b2AABB_GetPerimeter(b2AABB *self);
static void b2AABB_Combine_2(b2AABB *self, b2AABB aabb1, b2AABB aabb2);
static bool b2AABB_Contains(b2AABB *self, b2AABB aabb);
static void b2CollideCircles(b2Manifold *manifold, b2CircleShape *circleA, b2Transform xfA, b2CircleShape *circleB, b2Transform xfB);
static void b2CollidePolygonAndCircle(b2Manifold *manifold, b2PolygonShape *polygonA, b2Transform xfA, b2CircleShape *circleB, b2Transform xfB);
static void b2CollidePolygons(b2Manifold *manifold, b2PolygonShape *polyA, b2Transform xfA, b2PolygonShape *polyB, b2Transform xfB);
static void b2CollideEdgeAndCircle(b2Manifold *manifold, b2EdgeShape *edgeA, b2Transform xfA, b2CircleShape *circleB, b2Transform xfB);
static void b2CollideEdgeAndPolygon(b2Manifold *manifold, b2EdgeShape *edgeA, b2Transform xfA, b2PolygonShape *polygonB, b2Transform xfB);
static int32 b2ClipSegmentToLine(b2ClipVertex *vOut, b2ClipVertex *vIn, b2Vec2 normal, float32 offset, int32 vertexIndexA);
static bool b2TestOverlap(b2Shape *shapeA, int32 indexA, b2Shape *shapeB, int32 indexB, b2Transform xfA, b2Transform xfB);
static bool b2TestOverlap_2(b2AABB a, b2AABB b);
static void b2Shape_dtor(b2Shape *self);
static int32 b2Shape_GetType(b2Shape *self);
static b2Shape *b2Shape_ctor_2(b2Shape *self);
static b2ChainShape *b2ChainShape_ctor(b2ChainShape *self);
static void b2ChainShape_dtor(b2Shape *self0);
static void b2ChainShape_Clear(b2ChainShape *self);
static void b2ChainShape_CreateLoop(b2ChainShape *self, b2Vec2 *vertices, int32 count);
static void b2ChainShape_CreateChain(b2ChainShape *self, b2Vec2 *vertices, int32 count);
static b2Shape *b2ChainShape_Clone(b2Shape *self0, b2BlockAllocator *allocator);
static int32 b2ChainShape_GetChildCount(b2Shape *self0);
static void b2ChainShape_GetChildEdge(b2ChainShape *self, b2EdgeShape *edge, int32 index);
static bool b2ChainShape_TestPoint(b2Shape *self0, b2Transform xf, b2Vec2 p);
static bool b2ChainShape_RayCast(b2Shape *self0, b2RayCastOutput *output, b2RayCastInput input, b2Transform xf, int32 childIndex);
static void b2ChainShape_ComputeAABB(b2Shape *self0, b2AABB *aabb, b2Transform xf, int32 childIndex);
static void b2ChainShape_ComputeMass(b2Shape *self0, b2MassData *massData, float32 density);
static b2EdgeShape *b2EdgeShape_ctor(b2EdgeShape *self);
static void b2EdgeShape_Set(b2EdgeShape *self, b2Vec2 v1, b2Vec2 v2);
static b2Shape *b2EdgeShape_Clone(b2Shape *self0, b2BlockAllocator *allocator);
static int32 b2EdgeShape_GetChildCount(b2Shape *self0);
static bool b2EdgeShape_TestPoint(b2Shape *self0, b2Transform xf, b2Vec2 p);
static bool b2EdgeShape_RayCast(b2Shape *self0, b2RayCastOutput *output, b2RayCastInput input, b2Transform xf, int32 childIndex);
static void b2EdgeShape_ComputeAABB(b2Shape *self0, b2AABB *aabb, b2Transform xf, int32 childIndex);
static void b2EdgeShape_ComputeMass(b2Shape *self0, b2MassData *massData, float32 density);
static void b2EdgeShape_dtor(b2Shape *self0);
static b2CircleShape *b2CircleShape_ctor(b2CircleShape *self);
static b2Shape *b2CircleShape_Clone(b2Shape *self0, b2BlockAllocator *allocator);
static int32 b2CircleShape_GetChildCount(b2Shape *self0);
static bool b2CircleShape_TestPoint(b2Shape *self0, b2Transform transform, b2Vec2 p);
static bool b2CircleShape_RayCast(b2Shape *self0, b2RayCastOutput *output, b2RayCastInput input, b2Transform transform, int32 childIndex);
static void b2CircleShape_ComputeAABB(b2Shape *self0, b2AABB *aabb, b2Transform transform, int32 childIndex);
static void b2CircleShape_ComputeMass(b2Shape *self0, b2MassData *massData, float32 density);
static void b2CircleShape_dtor(b2Shape *self0);
static b2PolygonShape *b2PolygonShape_ctor(b2PolygonShape *self);
static b2Shape *b2PolygonShape_Clone(b2Shape *self0, b2BlockAllocator *allocator);
static int32 b2PolygonShape_GetChildCount(b2Shape *self0);
static void b2PolygonShape_Set(b2PolygonShape *self, b2Vec2 *vertices, int32 count);
static void b2PolygonShape_SetAsBox(b2PolygonShape *self, float32 hx, float32 hy);
static void b2PolygonShape_SetAsBox_2(b2PolygonShape *self, float32 hx, float32 hy, b2Vec2 center, float32 angle);
static bool b2PolygonShape_TestPoint(b2Shape *self0, b2Transform xf, b2Vec2 p);
static bool b2PolygonShape_RayCast(b2Shape *self0, b2RayCastOutput *output, b2RayCastInput input, b2Transform xf, int32 childIndex);
static void b2PolygonShape_ComputeAABB(b2Shape *self0, b2AABB *aabb, b2Transform xf, int32 childIndex);
static void b2PolygonShape_ComputeMass(b2Shape *self0, b2MassData *massData, float32 density);
static int32 b2PolygonShape_GetVertexCount(b2PolygonShape *self);
static b2Vec2 b2PolygonShape_GetVertex(b2PolygonShape *self, int32 index);
static bool b2PolygonShape_Validate(b2PolygonShape *self);
static void b2PolygonShape_dtor(b2Shape *self0);
static b2Vec2 ComputeCentroid(b2Vec2 *vs, int32 count);
static b2GrowableStack *b2GrowableStack_ctor(b2GrowableStack *self);
static void b2GrowableStack_dtor(b2GrowableStack *self);
static void b2GrowableStack_Push(b2GrowableStack *self, int element);
static int b2GrowableStack_Pop(b2GrowableStack *self);
static int32 b2GrowableStack_GetCount(b2GrowableStack *self);
static bool b2TreeNode_IsLeaf(b2TreeNode *self);
static b2DynamicTree *b2DynamicTree_ctor(b2DynamicTree *self);
static void b2DynamicTree_dtor(b2DynamicTree *self);
static int32 b2DynamicTree_CreateProxy(b2DynamicTree *self, b2AABB aabb, void *userData);
static void b2DynamicTree_DestroyProxy(b2DynamicTree *self, int32 proxyId);
static bool b2DynamicTree_MoveProxy(b2DynamicTree *self, int32 proxyId, b2AABB aabb, b2Vec2 displacement);
static void *b2DynamicTree_GetUserData(b2DynamicTree *self, int32 proxyId);
static b2AABB b2DynamicTree_GetFatAABB(b2DynamicTree *self, int32 proxyId);
static void b2DynamicTree_Query(b2DynamicTree *self, b2BroadPhase *callback, b2AABB aabb);
static void b2DynamicTree_Query_2(b2DynamicTree *self, b2WorldQueryWrapper *callback, b2AABB aabb);
static void b2DynamicTree_RayCast(b2DynamicTree *self, b2WorldRayCastWrapper *callback, b2RayCastInput input);
static void b2DynamicTree_ShiftOrigin(b2DynamicTree *self, b2Vec2 newOrigin);
static int32 b2DynamicTree_AllocateNode(b2DynamicTree *self);
static void b2DynamicTree_FreeNode(b2DynamicTree *self, int32 nodeId);
static void b2DynamicTree_InsertLeaf(b2DynamicTree *self, int32 leaf);
static void b2DynamicTree_RemoveLeaf(b2DynamicTree *self, int32 leaf);
static int32 b2DynamicTree_Balance(b2DynamicTree *self, int32 iA);
static b2BroadPhase *b2BroadPhase_ctor(b2BroadPhase *self);
static void b2BroadPhase_dtor(b2BroadPhase *self);
static int32 b2BroadPhase_CreateProxy(b2BroadPhase *self, b2AABB aabb, void *userData);
static void b2BroadPhase_DestroyProxy(b2BroadPhase *self, int32 proxyId);
static void b2BroadPhase_MoveProxy(b2BroadPhase *self, int32 proxyId, b2AABB aabb, b2Vec2 displacement);
static void b2BroadPhase_TouchProxy(b2BroadPhase *self, int32 proxyId);
static void *b2BroadPhase_GetUserData(b2BroadPhase *self, int32 proxyId);
static bool b2BroadPhase_TestOverlap(b2BroadPhase *self, int32 proxyIdA, int32 proxyIdB);
static void b2BroadPhase_UpdatePairs(b2BroadPhase *self, b2ContactManager *callback);
static void b2BroadPhase_Query(b2BroadPhase *self, b2WorldQueryWrapper *callback, b2AABB aabb);
static void b2BroadPhase_RayCast(b2BroadPhase *self, b2WorldRayCastWrapper *callback, b2RayCastInput input);
static void b2BroadPhase_ShiftOrigin(b2BroadPhase *self, b2Vec2 newOrigin);
static void b2BroadPhase_BufferMove(b2BroadPhase *self, int32 proxyId);
static void b2BroadPhase_UnBufferMove(b2BroadPhase *self, int32 proxyId);
static bool b2BroadPhase_QueryCallback(b2BroadPhase *self, int32 proxyId);
static bool b2PairLessThan(b2Pair pair1, b2Pair pair2);
static void b2EPCollider_Collide(b2EPCollider *self, b2Manifold *manifold, b2EdgeShape *edgeA, b2Transform xfA, b2PolygonShape *polygonB, b2Transform xfB);
static b2EPAxis b2EPCollider_ComputeEdgeSeparation(b2EPCollider *self);
static b2EPAxis b2EPCollider_ComputePolygonSeparation(b2EPCollider *self);
static float32 b2FindMaxSeparation(int32 *edgeIndex, b2PolygonShape *poly1, b2Transform xf1, b2PolygonShape *poly2, b2Transform xf2);
static void b2FindIncidentEdge(b2ClipVertex *c, b2PolygonShape *poly1, b2Transform xf1, int32 edge1, b2PolygonShape *poly2, b2Transform xf2);
static b2DistanceProxy *b2DistanceProxy_ctor(b2DistanceProxy *self);
static void b2DistanceProxy_Set(b2DistanceProxy *self, b2Shape *shape, int32 index);
static int32 b2DistanceProxy_GetSupport(b2DistanceProxy *self, b2Vec2 d);
static b2Vec2 b2DistanceProxy_GetVertex(b2DistanceProxy *self, int32 index);
static b2DistanceInput *b2DistanceInput_ctor(b2DistanceInput *self);
static void b2Distance_2(b2DistanceOutput *output, b2SimplexCache *cache, b2DistanceInput *input);
static void b2Simplex_ReadCache(b2Simplex *self, b2SimplexCache *cache, b2DistanceProxy *proxyA, b2Transform transformA, b2DistanceProxy *proxyB, b2Transform transformB);
static void b2Simplex_WriteCache(b2Simplex *self, b2SimplexCache *cache);
static b2Vec2 b2Simplex_GetSearchDirection(b2Simplex *self);
static b2Vec2 b2Simplex_GetClosestPoint(b2Simplex *self);
static void b2Simplex_GetWitnessPoints(b2Simplex *self, b2Vec2 *pA, b2Vec2 *pB);
static float32 b2Simplex_GetMetric(b2Simplex *self);
static void b2Simplex_Solve2(b2Simplex *self);
static void b2Simplex_Solve3(b2Simplex *self);
static b2TOIInput *b2TOIInput_ctor(b2TOIInput *self);
static void b2TimeOfImpact(b2TOIOutput *output, b2TOIInput *input);
static float32 b2SeparationFunction_Initialize(b2SeparationFunction *self, b2SimplexCache *cache, b2DistanceProxy *proxyA, b2Sweep sweepA, b2DistanceProxy *proxyB, b2Sweep sweepB, float32 t1);
static float32 b2SeparationFunction_FindMinSeparation(b2SeparationFunction *self, int32 *indexA, int32 *indexB, float32 t);
static float32 b2SeparationFunction_Evaluate(b2SeparationFunction *self, int32 indexA, int32 indexB, float32 t);
static b2StackAllocator *b2StackAllocator_ctor(b2StackAllocator *self);
static void b2StackAllocator_dtor(b2StackAllocator *self);
static void *b2StackAllocator_Allocate(b2StackAllocator *self, int32 size);
static void b2StackAllocator_Free(b2StackAllocator *self, void *p);
static b2BodyDef *b2BodyDef_ctor(b2BodyDef *self);
static b2Fixture *b2Body_CreateFixture(b2Body *self, b2FixtureDef *def);
static void b2Body_DestroyFixture(b2Body *self, b2Fixture *fixture);
static void b2Body_SetTransform(b2Body *self, b2Vec2 position, float32 angle);
static b2Transform b2Body_GetTransform(b2Body *self);
static b2Vec2 b2Body_GetPosition(b2Body *self);
static float32 b2Body_GetAngle(b2Body *self);
static b2Vec2 b2Body_GetWorldCenter(b2Body *self);
static b2Vec2 b2Body_GetLocalCenter(b2Body *self);
static void b2Body_SetLinearVelocity(b2Body *self, b2Vec2 v);
static b2Vec2 b2Body_GetLinearVelocity(b2Body *self);
static void b2Body_SetAngularVelocity(b2Body *self, float32 w);
static float32 b2Body_GetAngularVelocity(b2Body *self);
static void b2Body_ApplyForce(b2Body *self, b2Vec2 force, b2Vec2 point, bool wake);
static void b2Body_ApplyForceToCenter(b2Body *self, b2Vec2 force, bool wake);
static void b2Body_ApplyTorque(b2Body *self, float32 torque, bool wake);
static void b2Body_ApplyLinearImpulse(b2Body *self, b2Vec2 impulse, b2Vec2 point, bool wake);
static void b2Body_ApplyAngularImpulse(b2Body *self, float32 impulse, bool wake);
static float32 b2Body_GetMass(b2Body *self);
static float32 b2Body_GetInertia(b2Body *self);
static void b2Body_GetMassData(b2Body *self, b2MassData *data);
static void b2Body_SetMassData(b2Body *self, b2MassData *massData);
static void b2Body_ResetMassData(b2Body *self);
static b2Vec2 b2Body_GetWorldPoint(b2Body *self, b2Vec2 localPoint);
static b2Vec2 b2Body_GetWorldVector(b2Body *self, b2Vec2 localVector);
static b2Vec2 b2Body_GetLocalPoint(b2Body *self, b2Vec2 worldPoint);
static b2Vec2 b2Body_GetLocalVector(b2Body *self, b2Vec2 worldVector);
static b2Vec2 b2Body_GetLinearVelocityFromWorldPoint(b2Body *self, b2Vec2 worldPoint);
static b2Vec2 b2Body_GetLinearVelocityFromLocalPoint(b2Body *self, b2Vec2 localPoint);
static float32 b2Body_GetLinearDamping(b2Body *self);
static void b2Body_SetLinearDamping(b2Body *self, float32 linearDamping);
static float32 b2Body_GetAngularDamping(b2Body *self);
static void b2Body_SetAngularDamping(b2Body *self, float32 angularDamping);
static float32 b2Body_GetGravityScale(b2Body *self);
static void b2Body_SetGravityScale(b2Body *self, float32 scale);
static void b2Body_SetType(b2Body *self, int32 type);
static int32 b2Body_GetType(b2Body *self);
static void b2Body_SetBullet(b2Body *self, bool flag);
static bool b2Body_IsBullet(b2Body *self);
static void b2Body_SetSleepingAllowed(b2Body *self, bool flag);
static bool b2Body_IsSleepingAllowed(b2Body *self);
static void b2Body_SetAwake(b2Body *self, bool flag);
static bool b2Body_IsAwake(b2Body *self);
static void b2Body_SetActive(b2Body *self, bool flag);
static bool b2Body_IsActive(b2Body *self);
static void b2Body_SetFixedRotation(b2Body *self, bool flag);
static bool b2Body_IsFixedRotation(b2Body *self);
static b2Fixture *b2Body_GetFixtureList(b2Body *self);
static b2JointEdge *b2Body_GetJointList(b2Body *self);
static b2ContactEdge *b2Body_GetContactList(b2Body *self);
static b2Body *b2Body_GetNext(b2Body *self);
static void *b2Body_GetUserData(b2Body *self);
static b2World *b2Body_GetWorld(b2Body *self);
static b2Body *b2Body_ctor(b2Body *self, b2BodyDef *bd, b2World *world);
static void b2Body_dtor(b2Body *self);
static void b2Body_SynchronizeFixtures(b2Body *self);
static void b2Body_SynchronizeTransform(b2Body *self);
static bool b2Body_ShouldCollide(b2Body *self, b2Body *other);
static void b2Body_Advance(b2Body *self, float32 alpha);
static b2Filter *b2Filter_ctor(b2Filter *self);
static b2FixtureDef *b2FixtureDef_ctor(b2FixtureDef *self);
static int32 b2Fixture_GetType(b2Fixture *self);
static b2Shape *b2Fixture_GetShape(b2Fixture *self);
static void b2Fixture_SetSensor(b2Fixture *self, bool sensor);
static bool b2Fixture_IsSensor(b2Fixture *self);
static void b2Fixture_SetFilterData(b2Fixture *self, b2Filter filter);
static b2Filter b2Fixture_GetFilterData(b2Fixture *self);
static void b2Fixture_Refilter(b2Fixture *self);
static b2Body *b2Fixture_GetBody(b2Fixture *self);
static b2Fixture *b2Fixture_GetNext(b2Fixture *self);
static void *b2Fixture_GetUserData(b2Fixture *self);
static bool b2Fixture_TestPoint(b2Fixture *self, b2Vec2 p);
static bool b2Fixture_RayCast(b2Fixture *self, b2RayCastOutput *output, b2RayCastInput input, int32 childIndex);
static void b2Fixture_GetMassData(b2Fixture *self, b2MassData *massData);
static void b2Fixture_SetDensity(b2Fixture *self, float32 density);
static float32 b2Fixture_GetDensity(b2Fixture *self);
static float32 b2Fixture_GetFriction(b2Fixture *self);
static void b2Fixture_SetFriction(b2Fixture *self, float32 friction);
static float32 b2Fixture_GetRestitution(b2Fixture *self);
static void b2Fixture_SetRestitution(b2Fixture *self, float32 restitution);
static b2AABB b2Fixture_GetAABB(b2Fixture *self, int32 childIndex);
static b2Fixture *b2Fixture_ctor(b2Fixture *self);
static void b2Fixture_Create(b2Fixture *self, b2BlockAllocator *allocator, b2Body *body, b2FixtureDef *def);
static void b2Fixture_Destroy(b2Fixture *self, b2BlockAllocator *allocator);
static void b2Fixture_CreateProxies(b2Fixture *self, b2BroadPhase *broadPhase, b2Transform xf);
static void b2Fixture_DestroyProxies(b2Fixture *self, b2BroadPhase *broadPhase);
static void b2Fixture_Synchronize(b2Fixture *self, b2BroadPhase *broadPhase, b2Transform transform1, b2Transform transform2);
static void b2Fixture_dtor(b2Fixture *self);
static float32 b2MixFriction(float32 friction1, float32 friction2);
static float32 b2MixRestitution(float32 restitution1, float32 restitution2);
static b2Manifold *b2Contact_GetManifold(b2Contact *self);
static void b2Contact_GetWorldManifold(b2Contact *self, b2WorldManifold *worldManifold);
static bool b2Contact_IsTouching(b2Contact *self);
static void b2Contact_SetEnabled(b2Contact *self, bool flag);
static bool b2Contact_IsEnabled(b2Contact *self);
static b2Contact *b2Contact_GetNext(b2Contact *self);
static b2Fixture *b2Contact_GetFixtureA(b2Contact *self);
static int32 b2Contact_GetChildIndexA(b2Contact *self);
static b2Fixture *b2Contact_GetFixtureB(b2Contact *self);
static int32 b2Contact_GetChildIndexB(b2Contact *self);
static void b2Contact_SetFriction(b2Contact *self, float32 friction);
static float32 b2Contact_GetFriction(b2Contact *self);
static void b2Contact_ResetFriction(b2Contact *self);
static void b2Contact_SetRestitution(b2Contact *self, float32 restitution);
static float32 b2Contact_GetRestitution(b2Contact *self);
static void b2Contact_ResetRestitution(b2Contact *self);
static void b2Contact_SetTangentSpeed(b2Contact *self, float32 speed);
static float32 b2Contact_GetTangentSpeed(b2Contact *self);
static void b2Contact_FlagForFiltering(b2Contact *self);
static void b2Contact_AddType(b2ContactCreateFcn *createFcn, b2ContactDestroyFcn *destoryFcn, int32 type1, int32 type2);
static void b2Contact_InitializeRegisters(void);
static b2Contact *b2Contact_Create(b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB, b2BlockAllocator *allocator);
static void b2Contact_Destroy_2(b2Contact *contact, b2BlockAllocator *allocator);
static b2Contact *b2Contact_ctor_2(b2Contact *self, b2Fixture *fA, int32 indexA, b2Fixture *fB, int32 indexB);
static void b2Contact_dtor(b2Contact *self);
static void b2Contact_Update(b2Contact *self, b2ContactListener *listener);
static b2Contact *b2ChainAndCircleContact_Create(b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB, b2BlockAllocator *allocator);
static void b2ChainAndCircleContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator);
static b2ChainAndCircleContact *b2ChainAndCircleContact_ctor(b2ChainAndCircleContact *self, b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB);
static void b2ChainAndCircleContact_dtor(b2Contact *self0);
static void b2ChainAndCircleContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB);
static b2Contact *b2ChainAndPolygonContact_Create(b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB, b2BlockAllocator *allocator);
static void b2ChainAndPolygonContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator);
static b2ChainAndPolygonContact *b2ChainAndPolygonContact_ctor(b2ChainAndPolygonContact *self, b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB);
static void b2ChainAndPolygonContact_dtor(b2Contact *self0);
static void b2ChainAndPolygonContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB);
static b2Contact *b2CircleContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator);
static void b2CircleContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator);
static b2CircleContact *b2CircleContact_ctor(b2CircleContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB);
static void b2CircleContact_dtor(b2Contact *self0);
static void b2CircleContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB);
static void b2ContactListener_dtor(b2ContactListener *self);
static void b2ContactListener_BeginContact(b2ContactListener *self, b2Contact *contact);
static void b2ContactListener_EndContact(b2ContactListener *self, b2Contact *contact);
static void b2ContactListener_PreSolve(b2ContactListener *self, b2Contact *contact, b2Manifold *oldManifold);
static void b2ContactListener_PostSolve(b2ContactListener *self, b2Contact *contact, b2ContactImpulse *impulse);
static b2Contact *b2PolygonAndCircleContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator);
static void b2PolygonAndCircleContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator);
static b2PolygonAndCircleContact *b2PolygonAndCircleContact_ctor(b2PolygonAndCircleContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB);
static void b2PolygonAndCircleContact_dtor(b2Contact *self0);
static void b2PolygonAndCircleContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB);
static b2Contact *b2PolygonContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator);
static void b2PolygonContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator);
static b2PolygonContact *b2PolygonContact_ctor(b2PolygonContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB);
static void b2PolygonContact_dtor(b2Contact *self0);
static void b2PolygonContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB);
static b2Contact *b2EdgeAndCircleContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator);
static void b2EdgeAndCircleContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator);
static b2EdgeAndCircleContact *b2EdgeAndCircleContact_ctor(b2EdgeAndCircleContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB);
static void b2EdgeAndCircleContact_dtor(b2Contact *self0);
static void b2EdgeAndCircleContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB);
static b2Contact *b2EdgeAndPolygonContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator);
static void b2EdgeAndPolygonContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator);
static b2EdgeAndPolygonContact *b2EdgeAndPolygonContact_ctor(b2EdgeAndPolygonContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB);
static void b2EdgeAndPolygonContact_dtor(b2Contact *self0);
static void b2EdgeAndPolygonContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB);
static b2ContactSolver *b2ContactSolver_ctor(b2ContactSolver *self, b2ContactSolverDef *def);
static void b2ContactSolver_dtor(b2ContactSolver *self);
static void b2ContactSolver_InitializeVelocityConstraints(b2ContactSolver *self);
static void b2ContactSolver_WarmStart(b2ContactSolver *self);
static void b2ContactSolver_SolveVelocityConstraints(b2ContactSolver *self);
static void b2ContactSolver_StoreImpulses(b2ContactSolver *self);
static bool b2ContactSolver_SolvePositionConstraints(b2ContactSolver *self);
static bool b2ContactSolver_SolveTOIPositionConstraints(b2ContactSolver *self, int32 toiIndexA, int32 toiIndexB);
static b2ContactManager *b2ContactManager_ctor(b2ContactManager *self);
static void b2ContactManager_AddPair(b2ContactManager *self, void *proxyUserDataA, void *proxyUserDataB);
static void b2ContactManager_FindNewContacts(b2ContactManager *self);
static void b2ContactManager_Destroy(b2ContactManager *self, b2Contact *c);
static void b2ContactManager_Collide(b2ContactManager *self);
static void b2ContactManager_dtor(b2ContactManager *self);
static b2World *b2World_ctor(b2World *self, b2Vec2 gravity);
static void b2World_dtor(b2World *self);
static void b2World_SetDestructionListener(b2World *self, b2DestructionListener *listener);
static void b2World_SetContactFilter(b2World *self, b2ContactFilter *filter);
static void b2World_SetContactListener(b2World *self, b2ContactListener *listener);
static b2Body *b2World_CreateBody(b2World *self, b2BodyDef *def);
static void b2World_DestroyBody(b2World *self, b2Body *b);
static b2Joint *b2World_CreateJoint(b2World *self, b2JointDef *def);
static void b2World_DestroyJoint(b2World *self, b2Joint *j);
static void b2World_Step(b2World *self, float32 dt, int32 velocityIterations, int32 positionIterations);
static void b2World_ClearForces(b2World *self);
static void b2World_QueryAABB(b2World *self, b2QueryCallback *callback, b2AABB aabb);
static void b2World_RayCast(b2World *self, b2RayCastCallback *callback, b2Vec2 point1, b2Vec2 point2);
static b2Body *b2World_GetBodyList(b2World *self);
static b2Joint *b2World_GetJointList(b2World *self);
static b2Contact *b2World_GetContactList(b2World *self);
static void b2World_SetAllowSleeping(b2World *self, bool flag);
static bool b2World_GetAllowSleeping(b2World *self);
static int32 b2World_GetBodyCount(b2World *self);
static int32 b2World_GetJointCount(b2World *self);
static int32 b2World_GetContactCount(b2World *self);
static void b2World_SetGravity(b2World *self, b2Vec2 gravity);
static b2Vec2 b2World_GetGravity(b2World *self);
static bool b2World_IsLocked(b2World *self);
static void b2World_ShiftOrigin(b2World *self, b2Vec2 newOrigin);
static void b2World_Solve(b2World *self, b2TimeStep *step);
static void b2World_SolveTOI(b2World *self, b2TimeStep *step);
static void b2PositionSolverManifold_Initialize(b2PositionSolverManifold *self, b2ContactPositionConstraint *pc, b2Transform xfA, b2Transform xfB, int32 index);
static b2JointDef *b2JointDef_ctor(b2JointDef *self);
static int32 b2Joint_GetType(b2Joint *self);
static b2Body *b2Joint_GetBodyA(b2Joint *self);
static b2Body *b2Joint_GetBodyB(b2Joint *self);
static b2Joint *b2Joint_GetNext(b2Joint *self);
static void *b2Joint_GetUserData(b2Joint *self);
static bool b2Joint_GetCollideConnected(b2Joint *self);
static void b2Joint_Dump(b2Joint *self);
static void b2Joint_ShiftOrigin(b2Joint *self, b2Vec2 newOrigin);
static b2Joint *b2Joint_Create(b2JointDef *def, b2BlockAllocator *allocator);
static void b2Joint_Destroy(b2Joint *joint, b2BlockAllocator *allocator);
static b2Joint *b2Joint_ctor(b2Joint *self, b2JointDef *def);
static void b2Joint_dtor(b2Joint *self);
static b2DistanceJointDef *b2DistanceJointDef_ctor(b2DistanceJointDef *self);
static void b2DistanceJointDef_Initialize(b2DistanceJointDef *self, b2Body *b1, b2Body *b2, b2Vec2 anchor1, b2Vec2 anchor2);
static b2Vec2 b2DistanceJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2DistanceJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2DistanceJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2DistanceJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static void b2DistanceJoint_SetLength(b2DistanceJoint *self, float32 length);
static float32 b2DistanceJoint_GetLength(b2DistanceJoint *self);
static void b2DistanceJoint_SetFrequency(b2DistanceJoint *self, float32 hz);
static float32 b2DistanceJoint_GetFrequency(b2DistanceJoint *self);
static void b2DistanceJoint_SetDampingRatio(b2DistanceJoint *self, float32 ratio);
static float32 b2DistanceJoint_GetDampingRatio(b2DistanceJoint *self);
static void b2DistanceJoint_Dump(b2Joint *self0);
static b2DistanceJoint *b2DistanceJoint_ctor(b2DistanceJoint *self, b2DistanceJointDef *def);
static void b2DistanceJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2DistanceJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2DistanceJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2DistanceJoint_dtor(b2Joint *self0);
static b2FrictionJointDef *b2FrictionJointDef_ctor(b2FrictionJointDef *self);
static void b2FrictionJointDef_Initialize(b2FrictionJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor);
static b2Vec2 b2FrictionJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2FrictionJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2FrictionJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2FrictionJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static void b2FrictionJoint_SetMaxForce(b2FrictionJoint *self, float32 force);
static float32 b2FrictionJoint_GetMaxForce(b2FrictionJoint *self);
static void b2FrictionJoint_SetMaxTorque(b2FrictionJoint *self, float32 torque);
static float32 b2FrictionJoint_GetMaxTorque(b2FrictionJoint *self);
static void b2FrictionJoint_Dump(b2Joint *self0);
static b2FrictionJoint *b2FrictionJoint_ctor(b2FrictionJoint *self, b2FrictionJointDef *def);
static void b2FrictionJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2FrictionJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2FrictionJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2FrictionJoint_dtor(b2Joint *self0);
static b2GearJointDef *b2GearJointDef_ctor(b2GearJointDef *self);
static b2Vec2 b2GearJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2GearJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2GearJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2GearJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static b2Joint *b2GearJoint_GetJoint1(b2GearJoint *self);
static b2Joint *b2GearJoint_GetJoint2(b2GearJoint *self);
static void b2GearJoint_SetRatio(b2GearJoint *self, float32 ratio);
static float32 b2GearJoint_GetRatio(b2GearJoint *self);
static void b2GearJoint_Dump(b2Joint *self0);
static b2GearJoint *b2GearJoint_ctor(b2GearJoint *self, b2GearJointDef *def);
static void b2GearJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2GearJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2GearJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2GearJoint_dtor(b2Joint *self0);
static b2RevoluteJointDef *b2RevoluteJointDef_ctor(b2RevoluteJointDef *self);
static void b2RevoluteJointDef_Initialize(b2RevoluteJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor);
static b2Vec2 b2RevoluteJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2RevoluteJoint_GetAnchorB(b2Joint *self0);
static float32 b2RevoluteJoint_GetReferenceAngle(b2RevoluteJoint *self);
static float32 b2RevoluteJoint_GetJointAngle(b2RevoluteJoint *self);
static float32 b2RevoluteJoint_GetJointSpeed(b2RevoluteJoint *self);
static bool b2RevoluteJoint_IsLimitEnabled(b2RevoluteJoint *self);
static void b2RevoluteJoint_EnableLimit(b2RevoluteJoint *self, bool flag);
static float32 b2RevoluteJoint_GetLowerLimit(b2RevoluteJoint *self);
static float32 b2RevoluteJoint_GetUpperLimit(b2RevoluteJoint *self);
static void b2RevoluteJoint_SetLimits(b2RevoluteJoint *self, float32 lower, float32 upper);
static bool b2RevoluteJoint_IsMotorEnabled(b2RevoluteJoint *self);
static void b2RevoluteJoint_EnableMotor(b2RevoluteJoint *self, bool flag);
static void b2RevoluteJoint_SetMotorSpeed(b2RevoluteJoint *self, float32 speed);
static float32 b2RevoluteJoint_GetMotorSpeed(b2RevoluteJoint *self);
static void b2RevoluteJoint_SetMaxMotorTorque(b2RevoluteJoint *self, float32 torque);
static float32 b2RevoluteJoint_GetMaxMotorTorque(b2RevoluteJoint *self);
static b2Vec2 b2RevoluteJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2RevoluteJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static float32 b2RevoluteJoint_GetMotorTorque(b2RevoluteJoint *self, float32 inv_dt);
static void b2RevoluteJoint_Dump(b2Joint *self0);
static b2RevoluteJoint *b2RevoluteJoint_ctor(b2RevoluteJoint *self, b2RevoluteJointDef *def);
static void b2RevoluteJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2RevoluteJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2RevoluteJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2RevoluteJoint_dtor(b2Joint *self0);
static b2PrismaticJointDef *b2PrismaticJointDef_ctor(b2PrismaticJointDef *self);
static void b2PrismaticJointDef_Initialize(b2PrismaticJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor, b2Vec2 axis);
static b2Vec2 b2PrismaticJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2PrismaticJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2PrismaticJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2PrismaticJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static b2Vec2 b2PrismaticJoint_GetLocalAxisA(b2PrismaticJoint *self);
static float32 b2PrismaticJoint_GetReferenceAngle(b2PrismaticJoint *self);
static float32 b2PrismaticJoint_GetJointTranslation(b2PrismaticJoint *self);
static float32 b2PrismaticJoint_GetJointSpeed(b2PrismaticJoint *self);
static bool b2PrismaticJoint_IsLimitEnabled(b2PrismaticJoint *self);
static void b2PrismaticJoint_EnableLimit(b2PrismaticJoint *self, bool flag);
static float32 b2PrismaticJoint_GetLowerLimit(b2PrismaticJoint *self);
static float32 b2PrismaticJoint_GetUpperLimit(b2PrismaticJoint *self);
static void b2PrismaticJoint_SetLimits(b2PrismaticJoint *self, float32 lower, float32 upper);
static bool b2PrismaticJoint_IsMotorEnabled(b2PrismaticJoint *self);
static void b2PrismaticJoint_EnableMotor(b2PrismaticJoint *self, bool flag);
static void b2PrismaticJoint_SetMotorSpeed(b2PrismaticJoint *self, float32 speed);
static float32 b2PrismaticJoint_GetMotorSpeed(b2PrismaticJoint *self);
static void b2PrismaticJoint_SetMaxMotorForce(b2PrismaticJoint *self, float32 force);
static float32 b2PrismaticJoint_GetMaxMotorForce(b2PrismaticJoint *self);
static float32 b2PrismaticJoint_GetMotorForce(b2PrismaticJoint *self, float32 inv_dt);
static void b2PrismaticJoint_Dump(b2Joint *self0);
static b2PrismaticJoint *b2PrismaticJoint_ctor(b2PrismaticJoint *self, b2PrismaticJointDef *def);
static void b2PrismaticJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2PrismaticJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2PrismaticJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2PrismaticJoint_dtor(b2Joint *self0);
static b2WheelJointDef *b2WheelJointDef_ctor(b2WheelJointDef *self);
static void b2WheelJointDef_Initialize(b2WheelJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor, b2Vec2 axis);
static b2Vec2 b2WheelJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2WheelJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2WheelJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2WheelJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static b2Vec2 b2WheelJoint_GetLocalAxisA(b2WheelJoint *self);
static float32 b2WheelJoint_GetJointTranslation(b2WheelJoint *self);
static float32 b2WheelJoint_GetJointSpeed(b2WheelJoint *self);
static bool b2WheelJoint_IsMotorEnabled(b2WheelJoint *self);
static void b2WheelJoint_EnableMotor(b2WheelJoint *self, bool flag);
static void b2WheelJoint_SetMotorSpeed(b2WheelJoint *self, float32 speed);
static float32 b2WheelJoint_GetMotorSpeed(b2WheelJoint *self);
static void b2WheelJoint_SetMaxMotorTorque(b2WheelJoint *self, float32 torque);
static float32 b2WheelJoint_GetMaxMotorTorque(b2WheelJoint *self);
static float32 b2WheelJoint_GetMotorTorque(b2WheelJoint *self, float32 inv_dt);
static void b2WheelJoint_SetSpringFrequencyHz(b2WheelJoint *self, float32 hz);
static float32 b2WheelJoint_GetSpringFrequencyHz(b2WheelJoint *self);
static void b2WheelJoint_SetSpringDampingRatio(b2WheelJoint *self, float32 ratio);
static float32 b2WheelJoint_GetSpringDampingRatio(b2WheelJoint *self);
static void b2WheelJoint_Dump(b2Joint *self0);
static b2WheelJoint *b2WheelJoint_ctor(b2WheelJoint *self, b2WheelJointDef *def);
static void b2WheelJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2WheelJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2WheelJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2WheelJoint_dtor(b2Joint *self0);
static b2MouseJointDef *b2MouseJointDef_ctor(b2MouseJointDef *self);
static b2Vec2 b2MouseJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2MouseJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2MouseJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2MouseJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static void b2MouseJoint_SetTarget(b2MouseJoint *self, b2Vec2 target);
static b2Vec2 b2MouseJoint_GetTarget(b2MouseJoint *self);
static void b2MouseJoint_SetMaxForce(b2MouseJoint *self, float32 force);
static float32 b2MouseJoint_GetMaxForce(b2MouseJoint *self);
static void b2MouseJoint_SetFrequency(b2MouseJoint *self, float32 hz);
static float32 b2MouseJoint_GetFrequency(b2MouseJoint *self);
static void b2MouseJoint_SetDampingRatio(b2MouseJoint *self, float32 ratio);
static float32 b2MouseJoint_GetDampingRatio(b2MouseJoint *self);
static void b2MouseJoint_Dump(b2Joint *self0);
static void b2MouseJoint_ShiftOrigin(b2Joint *self0, b2Vec2 newOrigin);
static b2MouseJoint *b2MouseJoint_ctor(b2MouseJoint *self, b2MouseJointDef *def);
static void b2MouseJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2MouseJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2MouseJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2MouseJoint_dtor(b2Joint *self0);
static b2PulleyJointDef *b2PulleyJointDef_ctor(b2PulleyJointDef *self);
static void b2PulleyJointDef_Initialize(b2PulleyJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 groundA, b2Vec2 groundB, b2Vec2 anchorA, b2Vec2 anchorB, float32 r);
static b2Vec2 b2PulleyJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2PulleyJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2PulleyJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2PulleyJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static b2Vec2 b2PulleyJoint_GetGroundAnchorA(b2PulleyJoint *self);
static b2Vec2 b2PulleyJoint_GetGroundAnchorB(b2PulleyJoint *self);
static float32 b2PulleyJoint_GetLengthA(b2PulleyJoint *self);
static float32 b2PulleyJoint_GetLengthB(b2PulleyJoint *self);
static float32 b2PulleyJoint_GetRatio(b2PulleyJoint *self);
static void b2PulleyJoint_Dump(b2Joint *self0);
static void b2PulleyJoint_ShiftOrigin(b2Joint *self0, b2Vec2 newOrigin);
static b2PulleyJoint *b2PulleyJoint_ctor(b2PulleyJoint *self, b2PulleyJointDef *def);
static void b2PulleyJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2PulleyJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2PulleyJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2PulleyJoint_dtor(b2Joint *self0);
static b2WeldJointDef *b2WeldJointDef_ctor(b2WeldJointDef *self);
static void b2WeldJointDef_Initialize(b2WeldJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor);
static b2Vec2 b2WeldJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2WeldJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2WeldJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2WeldJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static float32 b2WeldJoint_GetReferenceAngle(b2WeldJoint *self);
static void b2WeldJoint_SetFrequency(b2WeldJoint *self, float32 hz);
static float32 b2WeldJoint_GetFrequency(b2WeldJoint *self);
static void b2WeldJoint_SetDampingRatio(b2WeldJoint *self, float32 ratio);
static float32 b2WeldJoint_GetDampingRatio(b2WeldJoint *self);
static void b2WeldJoint_Dump(b2Joint *self0);
static b2WeldJoint *b2WeldJoint_ctor(b2WeldJoint *self, b2WeldJointDef *def);
static void b2WeldJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2WeldJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2WeldJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2WeldJoint_dtor(b2Joint *self0);
static b2RopeJointDef *b2RopeJointDef_ctor(b2RopeJointDef *self);
static b2Vec2 b2RopeJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2RopeJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2RopeJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2RopeJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static void b2RopeJoint_SetMaxLength(b2RopeJoint *self, float32 length);
static float32 b2RopeJoint_GetMaxLength(b2RopeJoint *self);
static void b2RopeJoint_Dump(b2Joint *self0);
static b2RopeJoint *b2RopeJoint_ctor(b2RopeJoint *self, b2RopeJointDef *def);
static void b2RopeJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2RopeJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2RopeJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2RopeJoint_dtor(b2Joint *self0);
static b2MotorJointDef *b2MotorJointDef_ctor(b2MotorJointDef *self);
static void b2MotorJointDef_Initialize(b2MotorJointDef *self, b2Body *bA, b2Body *bB);
static b2Vec2 b2MotorJoint_GetAnchorA(b2Joint *self0);
static b2Vec2 b2MotorJoint_GetAnchorB(b2Joint *self0);
static b2Vec2 b2MotorJoint_GetReactionForce(b2Joint *self0, float32 inv_dt);
static float32 b2MotorJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt);
static void b2MotorJoint_SetLinearOffset(b2MotorJoint *self, b2Vec2 linearOffset);
static b2Vec2 b2MotorJoint_GetLinearOffset(b2MotorJoint *self);
static void b2MotorJoint_SetAngularOffset(b2MotorJoint *self, float32 angularOffset);
static float32 b2MotorJoint_GetAngularOffset(b2MotorJoint *self);
static void b2MotorJoint_SetMaxForce(b2MotorJoint *self, float32 force);
static float32 b2MotorJoint_GetMaxForce(b2MotorJoint *self);
static void b2MotorJoint_SetMaxTorque(b2MotorJoint *self, float32 torque);
static float32 b2MotorJoint_GetMaxTorque(b2MotorJoint *self);
static void b2MotorJoint_SetCorrectionFactor(b2MotorJoint *self, float32 factor);
static float32 b2MotorJoint_GetCorrectionFactor(b2MotorJoint *self);
static void b2MotorJoint_Dump(b2Joint *self0);
static b2MotorJoint *b2MotorJoint_ctor(b2MotorJoint *self, b2MotorJointDef *def);
static void b2MotorJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data);
static void b2MotorJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data);
static bool b2MotorJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data);
static void b2MotorJoint_dtor(b2Joint *self0);
static b2Island *b2Island_ctor(b2Island *self, int32 bodyCapacity, int32 contactCapacity, int32 jointCapacity, b2StackAllocator *allocator, b2ContactListener *listener);
static void b2Island_dtor(b2Island *self);
static void b2Island_Clear(b2Island *self);
static void b2Island_Solve(b2Island *self, b2Profile *profile, b2TimeStep *step, b2Vec2 gravity, bool allowSleep);
static void b2Island_SolveTOI(b2Island *self, b2TimeStep *subStep, int32 toiIndexA, int32 toiIndexB);
static void b2Island_Add(b2Island *self, b2Body *body);
static void b2Island_Add_2(b2Island *self, b2Contact *contact);
static void b2Island_Add_3(b2Island *self, b2Joint *joint);
static void b2Island_Report(b2Island *self, b2ContactVelocityConstraint *constraints);
static bool b2WorldQueryWrapper_QueryCallback(b2WorldQueryWrapper *self, int32 proxyId);
static float32 b2WorldRayCastWrapper_RayCastCallback(b2WorldRayCastWrapper *self, b2RayCastInput input, int32 proxyId);

static const b2Contact_VT b2ChainAndCircleContact_vt = {.Evaluate = b2ChainAndCircleContact_Evaluate, .dtor = b2ChainAndCircleContact_dtor};
static const b2Contact_VT b2ChainAndPolygonContact_vt = {.Evaluate = b2ChainAndPolygonContact_Evaluate, .dtor = b2ChainAndPolygonContact_dtor};
static const b2Shape_VT b2ChainShape_vt = {.dtor = b2ChainShape_dtor, .Clone = b2ChainShape_Clone, .GetChildCount = b2ChainShape_GetChildCount, .TestPoint = b2ChainShape_TestPoint, .RayCast = b2ChainShape_RayCast, .ComputeAABB = b2ChainShape_ComputeAABB, .ComputeMass = b2ChainShape_ComputeMass};
static const b2Contact_VT b2CircleContact_vt = {.Evaluate = b2CircleContact_Evaluate, .dtor = b2CircleContact_dtor};
static const b2Shape_VT b2CircleShape_vt = {.dtor = b2CircleShape_dtor, .Clone = b2CircleShape_Clone, .GetChildCount = b2CircleShape_GetChildCount, .TestPoint = b2CircleShape_TestPoint, .RayCast = b2CircleShape_RayCast, .ComputeAABB = b2CircleShape_ComputeAABB, .ComputeMass = b2CircleShape_ComputeMass};
static const b2Contact_VT b2Contact_vt = {.dtor = b2Contact_dtor};
static const b2ContactListener_VT b2ContactListener_vt = {.dtor = b2ContactListener_dtor, .BeginContact = b2ContactListener_BeginContact, .EndContact = b2ContactListener_EndContact, .PreSolve = b2ContactListener_PreSolve, .PostSolve = b2ContactListener_PostSolve};
static const b2Joint_VT b2DistanceJoint_vt = {.GetAnchorA = b2DistanceJoint_GetAnchorA, .GetAnchorB = b2DistanceJoint_GetAnchorB, .GetReactionForce = b2DistanceJoint_GetReactionForce, .GetReactionTorque = b2DistanceJoint_GetReactionTorque, .Dump = b2DistanceJoint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2DistanceJoint_dtor, .InitVelocityConstraints = b2DistanceJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2DistanceJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2DistanceJoint_SolvePositionConstraints};
static const b2Contact_VT b2EdgeAndCircleContact_vt = {.Evaluate = b2EdgeAndCircleContact_Evaluate, .dtor = b2EdgeAndCircleContact_dtor};
static const b2Contact_VT b2EdgeAndPolygonContact_vt = {.Evaluate = b2EdgeAndPolygonContact_Evaluate, .dtor = b2EdgeAndPolygonContact_dtor};
static const b2Shape_VT b2EdgeShape_vt = {.dtor = b2EdgeShape_dtor, .Clone = b2EdgeShape_Clone, .GetChildCount = b2EdgeShape_GetChildCount, .TestPoint = b2EdgeShape_TestPoint, .RayCast = b2EdgeShape_RayCast, .ComputeAABB = b2EdgeShape_ComputeAABB, .ComputeMass = b2EdgeShape_ComputeMass};
static const b2Joint_VT b2FrictionJoint_vt = {.GetAnchorA = b2FrictionJoint_GetAnchorA, .GetAnchorB = b2FrictionJoint_GetAnchorB, .GetReactionForce = b2FrictionJoint_GetReactionForce, .GetReactionTorque = b2FrictionJoint_GetReactionTorque, .Dump = b2FrictionJoint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2FrictionJoint_dtor, .InitVelocityConstraints = b2FrictionJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2FrictionJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2FrictionJoint_SolvePositionConstraints};
static const b2Joint_VT b2GearJoint_vt = {.GetAnchorA = b2GearJoint_GetAnchorA, .GetAnchorB = b2GearJoint_GetAnchorB, .GetReactionForce = b2GearJoint_GetReactionForce, .GetReactionTorque = b2GearJoint_GetReactionTorque, .Dump = b2GearJoint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2GearJoint_dtor, .InitVelocityConstraints = b2GearJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2GearJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2GearJoint_SolvePositionConstraints};
static const b2Joint_VT b2Joint_vt = {.Dump = b2Joint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2Joint_dtor};
static const b2Joint_VT b2MotorJoint_vt = {.GetAnchorA = b2MotorJoint_GetAnchorA, .GetAnchorB = b2MotorJoint_GetAnchorB, .GetReactionForce = b2MotorJoint_GetReactionForce, .GetReactionTorque = b2MotorJoint_GetReactionTorque, .Dump = b2MotorJoint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2MotorJoint_dtor, .InitVelocityConstraints = b2MotorJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2MotorJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2MotorJoint_SolvePositionConstraints};
static const b2Joint_VT b2MouseJoint_vt = {.GetAnchorA = b2MouseJoint_GetAnchorA, .GetAnchorB = b2MouseJoint_GetAnchorB, .GetReactionForce = b2MouseJoint_GetReactionForce, .GetReactionTorque = b2MouseJoint_GetReactionTorque, .Dump = b2MouseJoint_Dump, .ShiftOrigin = b2MouseJoint_ShiftOrigin, .dtor = b2MouseJoint_dtor, .InitVelocityConstraints = b2MouseJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2MouseJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2MouseJoint_SolvePositionConstraints};
static const b2Contact_VT b2PolygonAndCircleContact_vt = {.Evaluate = b2PolygonAndCircleContact_Evaluate, .dtor = b2PolygonAndCircleContact_dtor};
static const b2Contact_VT b2PolygonContact_vt = {.Evaluate = b2PolygonContact_Evaluate, .dtor = b2PolygonContact_dtor};
static const b2Shape_VT b2PolygonShape_vt = {.dtor = b2PolygonShape_dtor, .Clone = b2PolygonShape_Clone, .GetChildCount = b2PolygonShape_GetChildCount, .TestPoint = b2PolygonShape_TestPoint, .RayCast = b2PolygonShape_RayCast, .ComputeAABB = b2PolygonShape_ComputeAABB, .ComputeMass = b2PolygonShape_ComputeMass};
static const b2Joint_VT b2PrismaticJoint_vt = {.GetAnchorA = b2PrismaticJoint_GetAnchorA, .GetAnchorB = b2PrismaticJoint_GetAnchorB, .GetReactionForce = b2PrismaticJoint_GetReactionForce, .GetReactionTorque = b2PrismaticJoint_GetReactionTorque, .Dump = b2PrismaticJoint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2PrismaticJoint_dtor, .InitVelocityConstraints = b2PrismaticJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2PrismaticJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2PrismaticJoint_SolvePositionConstraints};
static const b2Joint_VT b2PulleyJoint_vt = {.GetAnchorA = b2PulleyJoint_GetAnchorA, .GetAnchorB = b2PulleyJoint_GetAnchorB, .GetReactionForce = b2PulleyJoint_GetReactionForce, .GetReactionTorque = b2PulleyJoint_GetReactionTorque, .Dump = b2PulleyJoint_Dump, .ShiftOrigin = b2PulleyJoint_ShiftOrigin, .dtor = b2PulleyJoint_dtor, .InitVelocityConstraints = b2PulleyJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2PulleyJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2PulleyJoint_SolvePositionConstraints};
static const b2Joint_VT b2RevoluteJoint_vt = {.GetAnchorA = b2RevoluteJoint_GetAnchorA, .GetAnchorB = b2RevoluteJoint_GetAnchorB, .GetReactionForce = b2RevoluteJoint_GetReactionForce, .GetReactionTorque = b2RevoluteJoint_GetReactionTorque, .Dump = b2RevoluteJoint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2RevoluteJoint_dtor, .InitVelocityConstraints = b2RevoluteJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2RevoluteJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2RevoluteJoint_SolvePositionConstraints};
static const b2Joint_VT b2RopeJoint_vt = {.GetAnchorA = b2RopeJoint_GetAnchorA, .GetAnchorB = b2RopeJoint_GetAnchorB, .GetReactionForce = b2RopeJoint_GetReactionForce, .GetReactionTorque = b2RopeJoint_GetReactionTorque, .Dump = b2RopeJoint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2RopeJoint_dtor, .InitVelocityConstraints = b2RopeJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2RopeJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2RopeJoint_SolvePositionConstraints};
static const b2Shape_VT b2Shape_vt = {.dtor = b2Shape_dtor};
static const b2Joint_VT b2WeldJoint_vt = {.GetAnchorA = b2WeldJoint_GetAnchorA, .GetAnchorB = b2WeldJoint_GetAnchorB, .GetReactionForce = b2WeldJoint_GetReactionForce, .GetReactionTorque = b2WeldJoint_GetReactionTorque, .Dump = b2WeldJoint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2WeldJoint_dtor, .InitVelocityConstraints = b2WeldJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2WeldJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2WeldJoint_SolvePositionConstraints};
static const b2Joint_VT b2WheelJoint_vt = {.GetAnchorA = b2WheelJoint_GetAnchorA, .GetAnchorB = b2WheelJoint_GetAnchorB, .GetReactionForce = b2WheelJoint_GetReactionForce, .GetReactionTorque = b2WheelJoint_GetReactionTorque, .Dump = b2WheelJoint_Dump, .ShiftOrigin = b2Joint_ShiftOrigin, .dtor = b2WheelJoint_dtor, .InitVelocityConstraints = b2WheelJoint_InitVelocityConstraints, .SolveVelocityConstraints = b2WheelJoint_SolveVelocityConstraints, .SolvePositionConstraints = b2WheelJoint_SolvePositionConstraints};

static uint8 b2BlockAllocator_s_blockSizeLookup[641];
static bool b2BlockAllocator_s_blockSizeLookupInitialized;
static int32 b2BlockAllocator_s_blockSizes[14] = {16, 32, 64, 96, 128, 160, 192, 224, 256, 320, 384, 448, 512, 640};
static bool b2Contact_s_initialized = false;
static b2ContactRegister b2Contact_s_registers[4][4];
static b2Vec2 b2Vec2_zero;
static int32 b2_blockSizes = 14;
static int32 b2_chunkArrayIncrement = 128;
static int32 b2_chunkSize = 16 * 1024;
static b2ContactFilter b2_defaultFilter;
static b2ContactListener b2_defaultListener;
static int32 b2_gjkCalls;
static int32 b2_gjkIters;
static int32 b2_gjkMaxIters;
static int32 b2_maxBlockSize = 640;
static int32 b2_maxStackEntries = 32;
static int32 b2_stackSize = 100 * 1024;
static int32 b2_toiCalls;
static int32 b2_toiIters;
static int32 b2_toiMaxIters;
static int32 b2_toiMaxRootIters;
static float32 b2_toiMaxTime;
static int32 b2_toiRootIters;
static float32 b2_toiTime;

static inline b2Rot b2Rot_make_2(float32 angle) { b2Rot r; b2Rot_ctor_2(&r, angle); return r; }
static inline b2Vec2 b2Vec2_make_2(float32 x, float32 y) { b2Vec2 r; b2Vec2_ctor_2(&r, x, y); return r; }
static inline b2Vec3 b2Vec3_make_2(float32 x, float32 y, float32 z) { b2Vec3 r; b2Vec3_ctor_2(&r, x, y, z); return r; }

static b2BlockAllocator *b2BlockAllocator_ctor(b2BlockAllocator *self) {
    b2Assert((b2_blockSizes < (127 * 2 + 1)));
    self->m_chunkSpace = b2_chunkArrayIncrement;
    self->m_chunkCount = 0;
    self->m_chunks = (b2Chunk *)(b2Alloc(self->m_chunkSpace * (int32)sizeof(b2Chunk)));
    memset(self->m_chunks, 0, self->m_chunkSpace * (int32)sizeof(b2Chunk));
    memset(self->m_freeLists, 0, (int32)sizeof((self->m_freeLists)));
    if (b2BlockAllocator_s_blockSizeLookupInitialized == false) {
        int32 j = 0;
        for (int32 i = 1; i <= b2_maxBlockSize; ++i) {
            b2Assert((j < b2_blockSizes));
            if (i <= b2BlockAllocator_s_blockSizes[j]) {
                b2BlockAllocator_s_blockSizeLookup[i] = (uint8)j;
            } else {
                ++j;
                b2BlockAllocator_s_blockSizeLookup[i] = (uint8)j;
            }
        }
        b2BlockAllocator_s_blockSizeLookupInitialized = true;
    }
    return self;
}
static void b2BlockAllocator_dtor(b2BlockAllocator *self) {
    for (int32 i = 0; i < self->m_chunkCount; ++i) {
        b2Free(self->m_chunks[i].blocks);
    }
    b2Free(self->m_chunks);
}
static void *b2BlockAllocator_Allocate(b2BlockAllocator *self, int32 size) {
    if (size == 0) {
        return NULL;
    }
    b2Assert((0 < size));
    if (size > b2_maxBlockSize) {
        return b2Alloc(size);
    }
    int32 index = b2BlockAllocator_s_blockSizeLookup[size];
    b2Assert((0 <= index && index < b2_blockSizes));
    if (self->m_freeLists[index]) {
        b2Block *block = self->m_freeLists[index];
        self->m_freeLists[index] = block->next;
        return block;
    } else {
        if (self->m_chunkCount == self->m_chunkSpace) {
            b2Chunk *oldChunks = self->m_chunks;
            self->m_chunkSpace += b2_chunkArrayIncrement;
            self->m_chunks = (b2Chunk *)(b2Alloc(self->m_chunkSpace * (int32)sizeof(b2Chunk)));
            memcpy(self->m_chunks, oldChunks, self->m_chunkCount * (int32)sizeof(b2Chunk));
            memset(self->m_chunks + self->m_chunkCount, 0, b2_chunkArrayIncrement * (int32)sizeof(b2Chunk));
            b2Free(oldChunks);
        }
        b2Chunk *chunk = self->m_chunks + self->m_chunkCount;
        chunk->blocks = (b2Block *)(b2Alloc(b2_chunkSize));
        int32 blockSize = b2BlockAllocator_s_blockSizes[index];
        chunk->blockSize = blockSize;
        int32 blockCount = b2_chunkSize / blockSize;
        b2Assert((blockCount * blockSize <= b2_chunkSize));
        for (int32 i = 0; i < blockCount - 1; ++i) {
            b2Block *block = (b2Block *)((int8 *)chunk->blocks + blockSize * i);
            b2Block *next = (b2Block *)((int8 *)chunk->blocks + blockSize * (i + 1));
            block->next = next;
        }
        b2Block *last = (b2Block *)((int8 *)chunk->blocks + blockSize * (blockCount - 1));
        last->next = NULL;
        self->m_freeLists[index] = chunk->blocks->next;
        ++self->m_chunkCount;
        return chunk->blocks;
    }
}
static void b2BlockAllocator_Free(b2BlockAllocator *self, void *p, int32 size) {
    if (size == 0) {
        return;
    }
    b2Assert((0 < size));
    if (size > b2_maxBlockSize) {
        b2Free(p);
        return;
    }
    int32 index = b2BlockAllocator_s_blockSizeLookup[size];
    b2Assert((0 <= index && index < b2_blockSizes));
    b2Block *block = (b2Block *)p;
    block->next = self->m_freeLists[index];
    self->m_freeLists[index] = block;
}
static bool b2IsValid(float32 x) {
    return isfinite(x);
}
static b2Vec2 *b2Vec2_ctor_2(b2Vec2 *self, float32 x, float32 y) {
    self->x = x;
    self->y = y;
    return self;
}
static void b2Vec2_SetZero(b2Vec2 *self) {
    self->x = 0.0f;
    self->y = 0.0f;
}
static void b2Vec2_Set(b2Vec2 *self, float32 x_, float32 y_) {
    self->x = x_;
    self->y = y_;
}
static b2Vec2 b2Vec2_neg(b2Vec2 *self) {
    b2Vec2 v;
    b2Vec2_Set(&v, -self->x, -self->y);
    return v;
}
static void b2Vec2_addto(b2Vec2 *self, b2Vec2 v) {
    self->x += v.x;
    self->y += v.y;
}
static void b2Vec2_subfrom(b2Vec2 *self, b2Vec2 v) {
    self->x -= v.x;
    self->y -= v.y;
}
static void b2Vec2_mulby(b2Vec2 *self, float32 a) {
    self->x *= a;
    self->y *= a;
}
static float32 b2Vec2_Length(b2Vec2 *self) {
    return sqrtf(self->x * self->x + self->y * self->y);
}
static float32 b2Vec2_LengthSquared(b2Vec2 *self) {
    return self->x * self->x + self->y * self->y;
}
static float32 b2Vec2_Normalize(b2Vec2 *self) {
    float32 length = b2Vec2_Length(self);
    if (length < 1.1920929E-7f) {
        return 0.0f;
    }
    float32 invLength = 1.0f / length;
    self->x *= invLength;
    self->y *= invLength;
    return length;
}
static bool b2Vec2_IsValid(b2Vec2 *self) {
    return b2IsValid(self->x) && b2IsValid(self->y);
}
static b2Vec3 *b2Vec3_ctor_2(b2Vec3 *self, float32 x, float32 y, float32 z) {
    self->x = x;
    self->y = y;
    self->z = z;
    return self;
}
static void b2Vec3_SetZero(b2Vec3 *self) {
    self->x = 0.0f;
    self->y = 0.0f;
    self->z = 0.0f;
}
static void b2Vec3_Set(b2Vec3 *self, float32 x_, float32 y_, float32 z_) {
    self->x = x_;
    self->y = y_;
    self->z = z_;
}
static b2Vec3 b2Vec3_neg(b2Vec3 *self) {
    b2Vec3 v;
    b2Vec3_Set(&v, -self->x, -self->y, -self->z);
    return v;
}
static void b2Vec3_addto(b2Vec3 *self, b2Vec3 v) {
    self->x += v.x;
    self->y += v.y;
    self->z += v.z;
}
static void b2Vec3_mulby(b2Vec3 *self, float32 s) {
    self->x *= s;
    self->y *= s;
    self->z *= s;
}
static void b2Mat22_SetZero(b2Mat22 *self) {
    self->ex.x = 0.0f;
    self->ey.x = 0.0f;
    self->ex.y = 0.0f;
    self->ey.y = 0.0f;
}
static b2Mat22 b2Mat22_GetInverse(b2Mat22 *self) {
    float32 a = self->ex.x;
    float32 b = self->ey.x;
    float32 c = self->ex.y;
    float32 d = self->ey.y;
    b2Mat22 B;
    float32 det = a * d - b * c;
    if (det != 0.0f) {
        det = 1.0f / det;
    }
    B.ex.x = det * d;
    B.ey.x = -det * b;
    B.ex.y = -det * c;
    B.ey.y = det * a;
    return B;
}
static b2Vec2 b2Mat22_Solve(b2Mat22 *self, b2Vec2 b) {
    float32 a11 = self->ex.x;
    float32 a12 = self->ey.x;
    float32 a21 = self->ex.y;
    float32 a22 = self->ey.y;
    float32 det = a11 * a22 - a12 * a21;
    if (det != 0.0f) {
        det = 1.0f / det;
    }
    b2Vec2 x;
    x.x = det * (a22 * b.x - a12 * b.y);
    x.y = det * (a11 * b.y - a21 * b.x);
    return x;
}
static b2Vec3 b2Mat33_Solve33(b2Mat33 *self, b2Vec3 b) {
    float32 det = b2Dot_2(self->ex, b2Cross_4(self->ey, self->ez));
    if (det != 0.0f) {
        det = 1.0f / det;
    }
    b2Vec3 x;
    x.x = det * b2Dot_2(b, b2Cross_4(self->ey, self->ez));
    x.y = det * b2Dot_2(self->ex, b2Cross_4(b, self->ez));
    x.z = det * b2Dot_2(self->ex, b2Cross_4(self->ey, b));
    return x;
}
static b2Vec2 b2Mat33_Solve22(b2Mat33 *self, b2Vec2 b) {
    float32 a11 = self->ex.x;
    float32 a12 = self->ey.x;
    float32 a21 = self->ex.y;
    float32 a22 = self->ey.y;
    float32 det = a11 * a22 - a12 * a21;
    if (det != 0.0f) {
        det = 1.0f / det;
    }
    b2Vec2 x;
    x.x = det * (a22 * b.x - a12 * b.y);
    x.y = det * (a11 * b.y - a21 * b.x);
    return x;
}
static void b2Mat33_GetInverse22(b2Mat33 *self, b2Mat33 *M) {
    float32 a = self->ex.x;
    float32 b = self->ey.x;
    float32 c = self->ex.y;
    float32 d = self->ey.y;
    float32 det = a * d - b * c;
    if (det != 0.0f) {
        det = 1.0f / det;
    }
    M->ex.x = det * d;
    M->ey.x = -det * b;
    M->ex.z = 0.0f;
    M->ex.y = -det * c;
    M->ey.y = det * a;
    M->ey.z = 0.0f;
    M->ez.x = 0.0f;
    M->ez.y = 0.0f;
    M->ez.z = 0.0f;
}
static void b2Mat33_GetSymInverse33(b2Mat33 *self, b2Mat33 *M) {
    float32 det = b2Dot_2(self->ex, b2Cross_4(self->ey, self->ez));
    if (det != 0.0f) {
        det = 1.0f / det;
    }
    float32 a11 = self->ex.x;
    float32 a12 = self->ey.x;
    float32 a13 = self->ez.x;
    float32 a22 = self->ey.y;
    float32 a23 = self->ez.y;
    float32 a33 = self->ez.z;
    M->ex.x = det * (a22 * a33 - a23 * a23);
    M->ex.y = det * (a13 * a23 - a12 * a33);
    M->ex.z = det * (a12 * a23 - a13 * a22);
    M->ey.x = M->ex.y;
    M->ey.y = det * (a11 * a33 - a13 * a13);
    M->ey.z = det * (a13 * a12 - a11 * a23);
    M->ez.x = M->ex.z;
    M->ez.y = M->ey.z;
    M->ez.z = det * (a11 * a22 - a12 * a12);
}
static b2Rot *b2Rot_ctor_2(b2Rot *self, float32 angle) {
    self->s = sinf(angle);
    self->c = cosf(angle);
    return self;
}
static void b2Rot_Set(b2Rot *self, float32 angle) {
    self->s = sinf(angle);
    self->c = cosf(angle);
}
static void b2Sweep_GetTransform(b2Sweep *self, b2Transform *xf, float32 beta) {
    xf->p = b2_add(b2_mul((1.0f - beta), self->c0), b2_mul(beta, self->c));
    float32 angle = (1.0f - beta) * self->a0 + beta * self->a;
    b2Rot_Set(&xf->q, angle);
    b2Vec2_subfrom(&xf->p, b2Mul_5(xf->q, self->localCenter));
}
static void b2Sweep_Advance(b2Sweep *self, float32 alpha) {
    b2Assert((self->alpha0 < 1.0f));
    float32 beta = (alpha - self->alpha0) / (1.0f - self->alpha0);
    b2Vec2_addto(&self->c0, b2_mul(beta, (b2_sub(self->c, self->c0))));
    self->a0 += beta * (self->a - self->a0);
    self->alpha0 = alpha;
}
static void b2Sweep_Normalize(b2Sweep *self) {
    float32 twoPi = 2.0f * 3.14159274f;
    float32 d = twoPi * floorf(self->a0 / twoPi);
    self->a0 -= d;
    self->a -= d;
}
static float32 b2Dot(b2Vec2 a, b2Vec2 b) {
    return a.x * b.x + a.y * b.y;
}
static float32 b2Cross(b2Vec2 a, b2Vec2 b) {
    return a.x * b.y - a.y * b.x;
}
static b2Vec2 b2Cross_2(b2Vec2 a, float32 s) {
    return b2Vec2_make_2(s * a.y, -s * a.x);
}
static b2Vec2 b2Cross_3(float32 s, b2Vec2 a) {
    return b2Vec2_make_2(-s * a.y, s * a.x);
}
static b2Vec2 b2Mul(b2Mat22 A, b2Vec2 v) {
    return b2Vec2_make_2(A.ex.x * v.x + A.ey.x * v.y, A.ex.y * v.x + A.ey.y * v.y);
}
static b2Vec2 b2_add(b2Vec2 a, b2Vec2 b) {
    return b2Vec2_make_2(a.x + b.x, a.y + b.y);
}
static b2Vec2 b2_sub(b2Vec2 a, b2Vec2 b) {
    return b2Vec2_make_2(a.x - b.x, a.y - b.y);
}
static b2Vec2 b2_mul(float32 s, b2Vec2 a) {
    return b2Vec2_make_2(s * a.x, s * a.y);
}
static float32 b2Distance(b2Vec2 a, b2Vec2 b) {
    b2Vec2 c = b2_sub(a, b);
    return b2Vec2_Length(&c);
}
static float32 b2DistanceSquared(b2Vec2 a, b2Vec2 b) {
    b2Vec2 c = b2_sub(a, b);
    return b2Dot(c, c);
}
static b2Vec3 b2_mul_2(float32 s, b2Vec3 a) {
    return b2Vec3_make_2(s * a.x, s * a.y, s * a.z);
}
static b2Vec3 b2_add_2(b2Vec3 a, b2Vec3 b) {
    return b2Vec3_make_2(a.x + b.x, a.y + b.y, a.z + b.z);
}
static b2Vec3 b2_sub_2(b2Vec3 a, b2Vec3 b) {
    return b2Vec3_make_2(a.x - b.x, a.y - b.y, a.z - b.z);
}
static float32 b2Dot_2(b2Vec3 a, b2Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static b2Vec3 b2Cross_4(b2Vec3 a, b2Vec3 b) {
    return b2Vec3_make_2(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static b2Vec3 b2Mul_3(b2Mat33 A, b2Vec3 v) {
    return b2_add_2(b2_add_2(b2_mul_2(v.x, A.ex), b2_mul_2(v.y, A.ey)), b2_mul_2(v.z, A.ez));
}
static b2Vec2 b2Mul22(b2Mat33 A, b2Vec2 v) {
    return b2Vec2_make_2(A.ex.x * v.x + A.ey.x * v.y, A.ex.y * v.x + A.ey.y * v.y);
}
static b2Rot b2MulT_3(b2Rot q, b2Rot r) {
    b2Rot qr;
    qr.s = q.c * r.s - q.s * r.c;
    qr.c = q.c * r.c + q.s * r.s;
    return qr;
}
static b2Vec2 b2Mul_5(b2Rot q, b2Vec2 v) {
    return b2Vec2_make_2(q.c * v.x - q.s * v.y, q.s * v.x + q.c * v.y);
}
static b2Vec2 b2MulT_4(b2Rot q, b2Vec2 v) {
    return b2Vec2_make_2(q.c * v.x + q.s * v.y, -q.s * v.x + q.c * v.y);
}
static b2Vec2 b2Mul_6(b2Transform T, b2Vec2 v) {
    float32 x = (T.q.c * v.x - T.q.s * v.y) + T.p.x;
    float32 y = (T.q.s * v.x + T.q.c * v.y) + T.p.y;
    return b2Vec2_make_2(x, y);
}
static b2Vec2 b2MulT_5(b2Transform T, b2Vec2 v) {
    float32 px = v.x - T.p.x;
    float32 py = v.y - T.p.y;
    float32 x = (T.q.c * px + T.q.s * py);
    float32 y = (-T.q.s * px + T.q.c * py);
    return b2Vec2_make_2(x, y);
}
static b2Transform b2MulT_6(b2Transform A, b2Transform B) {
    b2Transform C;
    C.q = b2MulT_3(A.q, B.q);
    C.p = b2MulT_4(A.q, b2_sub(B.p, A.p));
    return C;
}
static float b2Abs(float a) {
    return a > (float)0 ? a : -a;
}
static b2Vec2 b2Abs_4(b2Vec2 a) {
    return b2Vec2_make_2(b2Abs(a.x), b2Abs(a.y));
}
static float b2Min(float a, float b) {
    return a < b ? a : b;
}
static int b2Min_3(int a, int b) {
    return a < b ? a : b;
}
static b2Vec2 b2Min_4(b2Vec2 a, b2Vec2 b) {
    return b2Vec2_make_2(b2Min(a.x, b.x), b2Min(a.y, b.y));
}
static float b2Max(float a, float b) {
    return a > b ? a : b;
}
static int b2Max_3(int a, int b) {
    return a > b ? a : b;
}
static b2Vec2 b2Max_4(b2Vec2 a, b2Vec2 b) {
    return b2Vec2_make_2(b2Max(a.x, b.x), b2Max(a.y, b.y));
}
static float b2Clamp(float a, float low, float high) {
    return b2Max(low, b2Min(a, high));
}
static void b2WorldManifold_Initialize(b2WorldManifold *self, b2Manifold *manifold, b2Transform xfA, float32 radiusA, b2Transform xfB, float32 radiusB) {
    if (manifold->pointCount == 0) {
        return;
    }
    switch (manifold->type) {
        case b2Manifold_e_circles:
            {
                b2Vec2_Set(&self->normal, 1.0f, 0.0f);
                b2Vec2 pointA = b2Mul_6(xfA, manifold->localPoint);
                b2Vec2 pointB = b2Mul_6(xfB, manifold->points[0].localPoint);
                if (b2DistanceSquared(pointA, pointB) > 1.1920929E-7f * 1.1920929E-7f) {
                    self->normal = b2_sub(pointB, pointA);
                    b2Vec2_Normalize(&self->normal);
                }
                b2Vec2 cA = b2_add(pointA, b2_mul(radiusA, self->normal));
                b2Vec2 cB = b2_sub(pointB, b2_mul(radiusB, self->normal));
                self->points[0] = b2_mul(0.5f, (b2_add(cA, cB)));
                self->separations[0] = b2Dot(b2_sub(cB, cA), self->normal);
            }
        break;
        case b2Manifold_e_faceA:
            {
                self->normal = b2Mul_5(xfA.q, manifold->localNormal);
                b2Vec2 planePoint = b2Mul_6(xfA, manifold->localPoint);
                for (int32 i = 0; i < manifold->pointCount; ++i) {
                    b2Vec2 clipPoint = b2Mul_6(xfB, manifold->points[i].localPoint);
                    b2Vec2 cA = b2_add(clipPoint, b2_mul((radiusA - b2Dot(b2_sub(clipPoint, planePoint), self->normal)), self->normal));
                    b2Vec2 cB = b2_sub(clipPoint, b2_mul(radiusB, self->normal));
                    self->points[i] = b2_mul(0.5f, (b2_add(cA, cB)));
                    self->separations[i] = b2Dot(b2_sub(cB, cA), self->normal);
                }
            }
        break;
        case b2Manifold_e_faceB:
            {
                self->normal = b2Mul_5(xfB.q, manifold->localNormal);
                b2Vec2 planePoint = b2Mul_6(xfB, manifold->localPoint);
                for (int32 i = 0; i < manifold->pointCount; ++i) {
                    b2Vec2 clipPoint = b2Mul_6(xfA, manifold->points[i].localPoint);
                    b2Vec2 cB = b2_add(clipPoint, b2_mul((radiusB - b2Dot(b2_sub(clipPoint, planePoint), self->normal)), self->normal));
                    b2Vec2 cA = b2_sub(clipPoint, b2_mul(radiusA, self->normal));
                    self->points[i] = b2_mul(0.5f, (b2_add(cA, cB)));
                    self->separations[i] = b2Dot(b2_sub(cA, cB), self->normal);
                }
                self->normal = b2Vec2_neg(&self->normal);
            }
        break;
    }
}
static b2Vec2 b2AABB_GetCenter(b2AABB *self) {
    return b2_mul(0.5f, (b2_add(self->lowerBound, self->upperBound)));
}
static b2Vec2 b2AABB_GetExtents(b2AABB *self) {
    return b2_mul(0.5f, (b2_sub(self->upperBound, self->lowerBound)));
}
static float32 b2AABB_GetPerimeter(b2AABB *self) {
    float32 wx = self->upperBound.x - self->lowerBound.x;
    float32 wy = self->upperBound.y - self->lowerBound.y;
    return 2.0f * (wx + wy);
}
static void b2AABB_Combine_2(b2AABB *self, b2AABB aabb1, b2AABB aabb2) {
    self->lowerBound = b2Min_4(aabb1.lowerBound, aabb2.lowerBound);
    self->upperBound = b2Max_4(aabb1.upperBound, aabb2.upperBound);
}
static bool b2AABB_Contains(b2AABB *self, b2AABB aabb) {
    bool result = true;
    result = result && self->lowerBound.x <= aabb.lowerBound.x;
    result = result && self->lowerBound.y <= aabb.lowerBound.y;
    result = result && aabb.upperBound.x <= self->upperBound.x;
    result = result && aabb.upperBound.y <= self->upperBound.y;
    return result;
}
static void b2CollideCircles(b2Manifold *manifold, b2CircleShape *circleA, b2Transform xfA, b2CircleShape *circleB, b2Transform xfB) {
    manifold->pointCount = 0;
    b2Vec2 pA = b2Mul_6(xfA, circleA->m_p);
    b2Vec2 pB = b2Mul_6(xfB, circleB->m_p);
    b2Vec2 d = b2_sub(pB, pA);
    float32 distSqr = b2Dot(d, d);
    float32 rA = ((b2Shape *)circleA)->m_radius;
    float32 rB = ((b2Shape *)circleB)->m_radius;
    float32 radius = rA + rB;
    if (distSqr > radius * radius) {
        return;
    }
    manifold->type = b2Manifold_e_circles;
    manifold->localPoint = circleA->m_p;
    b2Vec2_SetZero(&manifold->localNormal);
    manifold->pointCount = 1;
    manifold->points[0].localPoint = circleB->m_p;
    manifold->points[0].id.key = 0;
}
static void b2CollidePolygonAndCircle(b2Manifold *manifold, b2PolygonShape *polygonA, b2Transform xfA, b2CircleShape *circleB, b2Transform xfB) {
    manifold->pointCount = 0;
    b2Vec2 c = b2Mul_6(xfB, circleB->m_p);
    b2Vec2 cLocal = b2MulT_5(xfA, c);
    int32 normalIndex = 0;
    float32 separation = -3.40282347E+38f;
    float32 radius = ((b2Shape *)polygonA)->m_radius + ((b2Shape *)circleB)->m_radius;
    int32 vertexCount = polygonA->m_count;
    b2Vec2 *vertices = polygonA->m_vertices;
    b2Vec2 *normals = polygonA->m_normals;
    for (int32 i = 0; i < vertexCount; ++i) {
        float32 s = b2Dot(normals[i], b2_sub(cLocal, vertices[i]));
        if (s > radius) {
            return;
        }
        if (s > separation) {
            separation = s;
            normalIndex = i;
        }
    }
    int32 vertIndex1 = normalIndex;
    int32 vertIndex2 = vertIndex1 + 1 < vertexCount ? vertIndex1 + 1 : 0;
    b2Vec2 v1 = vertices[vertIndex1];
    b2Vec2 v2 = vertices[vertIndex2];
    if (separation < 1.1920929E-7f) {
        manifold->pointCount = 1;
        manifold->type = b2Manifold_e_faceA;
        manifold->localNormal = normals[normalIndex];
        manifold->localPoint = b2_mul(0.5f, (b2_add(v1, v2)));
        manifold->points[0].localPoint = circleB->m_p;
        manifold->points[0].id.key = 0;
        return;
    }
    float32 u1 = b2Dot(b2_sub(cLocal, v1), b2_sub(v2, v1));
    float32 u2 = b2Dot(b2_sub(cLocal, v2), b2_sub(v1, v2));
    if (u1 <= 0.0f) {
        if (b2DistanceSquared(cLocal, v1) > radius * radius) {
            return;
        }
        manifold->pointCount = 1;
        manifold->type = b2Manifold_e_faceA;
        manifold->localNormal = b2_sub(cLocal, v1);
        b2Vec2_Normalize(&manifold->localNormal);
        manifold->localPoint = v1;
        manifold->points[0].localPoint = circleB->m_p;
        manifold->points[0].id.key = 0;
    } else if (u2 <= 0.0f) {
        if (b2DistanceSquared(cLocal, v2) > radius * radius) {
            return;
        }
        manifold->pointCount = 1;
        manifold->type = b2Manifold_e_faceA;
        manifold->localNormal = b2_sub(cLocal, v2);
        b2Vec2_Normalize(&manifold->localNormal);
        manifold->localPoint = v2;
        manifold->points[0].localPoint = circleB->m_p;
        manifold->points[0].id.key = 0;
    } else {
        b2Vec2 faceCenter = b2_mul(0.5f, (b2_add(v1, v2)));
        float32 separation = b2Dot(b2_sub(cLocal, faceCenter), normals[vertIndex1]);
        if (separation > radius) {
            return;
        }
        manifold->pointCount = 1;
        manifold->type = b2Manifold_e_faceA;
        manifold->localNormal = normals[vertIndex1];
        manifold->localPoint = faceCenter;
        manifold->points[0].localPoint = circleB->m_p;
        manifold->points[0].id.key = 0;
    }
}
static void b2CollidePolygons(b2Manifold *manifold, b2PolygonShape *polyA, b2Transform xfA, b2PolygonShape *polyB, b2Transform xfB) {
    manifold->pointCount = 0;
    float32 totalRadius = ((b2Shape *)polyA)->m_radius + ((b2Shape *)polyB)->m_radius;
    int32 edgeA = 0;
    float32 separationA = b2FindMaxSeparation(&edgeA, polyA, xfA, polyB, xfB);
    if (separationA > totalRadius) {
        return;
    }
    int32 edgeB = 0;
    float32 separationB = b2FindMaxSeparation(&edgeB, polyB, xfB, polyA, xfA);
    if (separationB > totalRadius) {
        return;
    }
    b2PolygonShape *poly1;
    b2PolygonShape *poly2;
    b2Transform xf1;
    b2Transform xf2;
    int32 edge1;
    uint8 flip;
    float32 k_tol = 0.100000001f * 0.00499999989f;
    if (separationB > separationA + k_tol) {
        poly1 = polyB;
        poly2 = polyA;
        xf1 = xfB;
        xf2 = xfA;
        edge1 = edgeB;
        manifold->type = b2Manifold_e_faceB;
        flip = 1;
    } else {
        poly1 = polyA;
        poly2 = polyB;
        xf1 = xfA;
        xf2 = xfB;
        edge1 = edgeA;
        manifold->type = b2Manifold_e_faceA;
        flip = 0;
    }
    b2ClipVertex incidentEdge[2];
    b2FindIncidentEdge(incidentEdge, poly1, xf1, edge1, poly2, xf2);
    int32 count1 = poly1->m_count;
    b2Vec2 *vertices1 = poly1->m_vertices;
    int32 iv1 = edge1;
    int32 iv2 = edge1 + 1 < count1 ? edge1 + 1 : 0;
    b2Vec2 v11 = vertices1[iv1];
    b2Vec2 v12 = vertices1[iv2];
    b2Vec2 localTangent = b2_sub(v12, v11);
    b2Vec2_Normalize(&localTangent);
    b2Vec2 localNormal = b2Cross_2(localTangent, 1.0f);
    b2Vec2 planePoint = b2_mul(0.5f, (b2_add(v11, v12)));
    b2Vec2 tangent = b2Mul_5(xf1.q, localTangent);
    b2Vec2 normal = b2Cross_2(tangent, 1.0f);
    v11 = b2Mul_6(xf1, v11);
    v12 = b2Mul_6(xf1, v12);
    float32 frontOffset = b2Dot(normal, v11);
    float32 sideOffset1 = -b2Dot(tangent, v11) + totalRadius;
    float32 sideOffset2 = b2Dot(tangent, v12) + totalRadius;
    b2ClipVertex clipPoints1[2];
    b2ClipVertex clipPoints2[2];
    int np;
    np = b2ClipSegmentToLine(clipPoints1, incidentEdge, b2Vec2_neg(&tangent), sideOffset1, iv1);
    if (np < 2) {
        return;
    }
    np = b2ClipSegmentToLine(clipPoints2, clipPoints1, tangent, sideOffset2, iv2);
    if (np < 2) {
        return;
    }
    manifold->localNormal = localNormal;
    manifold->localPoint = planePoint;
    int32 pointCount = 0;
    for (int32 i = 0; i < 2; ++i) {
        float32 separation = b2Dot(normal, clipPoints2[i].v) - frontOffset;
        if (separation <= totalRadius) {
            b2ManifoldPoint *cp = manifold->points + pointCount;
            cp->localPoint = b2MulT_5(xf2, clipPoints2[i].v);
            cp->id = clipPoints2[i].id;
            if (flip) {
                b2ContactFeature cf = cp->id.cf;
                cp->id.cf.indexA = cf.indexB;
                cp->id.cf.indexB = cf.indexA;
                cp->id.cf.typeA = cf.typeB;
                cp->id.cf.typeB = cf.typeA;
            }
            ++pointCount;
        }
    }
    manifold->pointCount = pointCount;
}
static void b2CollideEdgeAndCircle(b2Manifold *manifold, b2EdgeShape *edgeA, b2Transform xfA, b2CircleShape *circleB, b2Transform xfB) {
    manifold->pointCount = 0;
    b2Vec2 Q = b2MulT_5(xfA, b2Mul_6(xfB, circleB->m_p));
    b2Vec2 A = edgeA->m_vertex1;
    b2Vec2 B = edgeA->m_vertex2;
    b2Vec2 e = b2_sub(B, A);
    float32 u = b2Dot(e, b2_sub(B, Q));
    float32 v = b2Dot(e, b2_sub(Q, A));
    float32 radius = ((b2Shape *)edgeA)->m_radius + ((b2Shape *)circleB)->m_radius;
    b2ContactFeature cf;
    cf.indexB = 0;
    cf.typeB = b2ContactFeature_e_vertex;
    if (v <= 0.0f) {
        b2Vec2 P = A;
        b2Vec2 d = b2_sub(Q, P);
        float32 dd = b2Dot(d, d);
        if (dd > radius * radius) {
            return;
        }
        if (edgeA->m_hasVertex0) {
            b2Vec2 A1 = edgeA->m_vertex0;
            b2Vec2 B1 = A;
            b2Vec2 e1 = b2_sub(B1, A1);
            float32 u1 = b2Dot(e1, b2_sub(B1, Q));
            if (u1 > 0.0f) {
                return;
            }
        }
        cf.indexA = 0;
        cf.typeA = b2ContactFeature_e_vertex;
        manifold->pointCount = 1;
        manifold->type = b2Manifold_e_circles;
        b2Vec2_SetZero(&manifold->localNormal);
        manifold->localPoint = P;
        manifold->points[0].id.key = 0;
        manifold->points[0].id.cf = cf;
        manifold->points[0].localPoint = circleB->m_p;
        return;
    }
    if (u <= 0.0f) {
        b2Vec2 P = B;
        b2Vec2 d = b2_sub(Q, P);
        float32 dd = b2Dot(d, d);
        if (dd > radius * radius) {
            return;
        }
        if (edgeA->m_hasVertex3) {
            b2Vec2 B2 = edgeA->m_vertex3;
            b2Vec2 A2 = B;
            b2Vec2 e2 = b2_sub(B2, A2);
            float32 v2 = b2Dot(e2, b2_sub(Q, A2));
            if (v2 > 0.0f) {
                return;
            }
        }
        cf.indexA = 1;
        cf.typeA = b2ContactFeature_e_vertex;
        manifold->pointCount = 1;
        manifold->type = b2Manifold_e_circles;
        b2Vec2_SetZero(&manifold->localNormal);
        manifold->localPoint = P;
        manifold->points[0].id.key = 0;
        manifold->points[0].id.cf = cf;
        manifold->points[0].localPoint = circleB->m_p;
        return;
    }
    float32 den = b2Dot(e, e);
    b2Assert((den > 0.0f));
    b2Vec2 P = b2_mul((1.0f / den), (b2_add(b2_mul(u, A), b2_mul(v, B))));
    b2Vec2 d = b2_sub(Q, P);
    float32 dd = b2Dot(d, d);
    if (dd > radius * radius) {
        return;
    }
    b2Vec2 n = b2Vec2_make_2(-e.y, e.x);
    if (b2Dot(n, b2_sub(Q, A)) < 0.0f) {
        b2Vec2_Set(&n, -n.x, -n.y);
    }
    b2Vec2_Normalize(&n);
    cf.indexA = 0;
    cf.typeA = b2ContactFeature_e_face;
    manifold->pointCount = 1;
    manifold->type = b2Manifold_e_faceA;
    manifold->localNormal = n;
    manifold->localPoint = A;
    manifold->points[0].id.key = 0;
    manifold->points[0].id.cf = cf;
    manifold->points[0].localPoint = circleB->m_p;
}
static void b2CollideEdgeAndPolygon(b2Manifold *manifold, b2EdgeShape *edgeA, b2Transform xfA, b2PolygonShape *polygonB, b2Transform xfB) {
    b2EPCollider collider;
    b2EPCollider_Collide(&collider, manifold, edgeA, xfA, polygonB, xfB);
}
static int32 b2ClipSegmentToLine(b2ClipVertex *vOut, b2ClipVertex *vIn, b2Vec2 normal, float32 offset, int32 vertexIndexA) {
    int32 numOut = 0;
    float32 distance0 = b2Dot(normal, vIn[0].v) - offset;
    float32 distance1 = b2Dot(normal, vIn[1].v) - offset;
    if (distance0 <= 0.0f) {
        vOut[numOut++] = vIn[0];
    }
    if (distance1 <= 0.0f) {
        vOut[numOut++] = vIn[1];
    }
    if (distance0 * distance1 < 0.0f) {
        float32 interp = distance0 / (distance0 - distance1);
        vOut[numOut].v = b2_add(vIn[0].v, b2_mul(interp, (b2_sub(vIn[1].v, vIn[0].v))));
        vOut[numOut].id.cf.indexA = (uint8)vertexIndexA;
        vOut[numOut].id.cf.indexB = vIn[0].id.cf.indexB;
        vOut[numOut].id.cf.typeA = b2ContactFeature_e_vertex;
        vOut[numOut].id.cf.typeB = b2ContactFeature_e_face;
        ++numOut;
    }
    return numOut;
}
static bool b2TestOverlap(b2Shape *shapeA, int32 indexA, b2Shape *shapeB, int32 indexB, b2Transform xfA, b2Transform xfB) {
    b2DistanceInput input;
    b2DistanceInput_ctor(&input);
    b2DistanceProxy_Set(&input.proxyA, shapeA, indexA);
    b2DistanceProxy_Set(&input.proxyB, shapeB, indexB);
    input.transformA = xfA;
    input.transformB = xfB;
    input.useRadii = true;
    b2SimplexCache cache;
    cache.count = 0;
    b2DistanceOutput output;
    b2Distance_2(&output, &cache, &input);
    return output.distance < 10.0f * 1.1920929E-7f;
}
static bool b2TestOverlap_2(b2AABB a, b2AABB b) {
    b2Vec2 d1;
    b2Vec2 d2;
    d1 = b2_sub(b.lowerBound, a.upperBound);
    d2 = b2_sub(a.lowerBound, b.upperBound);
    if (d1.x > 0.0f || d1.y > 0.0f) {
        return false;
    }
    if (d2.x > 0.0f || d2.y > 0.0f) {
        return false;
    }
    return true;
}
static void b2Shape_dtor(b2Shape *self) {
}
static int32 b2Shape_GetType(b2Shape *self) {
    return self->m_type;
}
static b2Shape *b2Shape_ctor_2(b2Shape *self) {
    self->vt = &b2Shape_vt;
    return self;
}
static b2ChainShape *b2ChainShape_ctor(b2ChainShape *self) {
    b2Shape_ctor_2((b2Shape *)self);
    ((b2Shape *)self)->vt = &b2ChainShape_vt;
    ((b2Shape *)self)->m_type = b2Shape_e_chain;
    ((b2Shape *)self)->m_radius = (2.0f * 0.00499999989f);
    self->m_vertices = NULL;
    self->m_count = 0;
    self->m_hasPrevVertex = false;
    self->m_hasNextVertex = false;
    return self;
}
static void b2ChainShape_dtor(b2Shape *self0) {
    b2ChainShape *self = (b2ChainShape *)self0;
    b2ChainShape_Clear(self);
}
static void b2ChainShape_Clear(b2ChainShape *self) {
    b2Free(self->m_vertices);
    self->m_vertices = NULL;
    self->m_count = 0;
}
static void b2ChainShape_CreateLoop(b2ChainShape *self, b2Vec2 *vertices, int32 count) {
    b2Assert((self->m_vertices == NULL && self->m_count == 0));
    b2Assert((count >= 3));
    for (int32 i = 1; i < count; ++i) {
        b2Vec2 v1 = vertices[i - 1];
        b2Vec2 v2 = vertices[i];
        b2Assert((b2DistanceSquared(v1, v2) > 0.00499999989f * 0.00499999989f));
    }
    self->m_count = count + 1;
    self->m_vertices = (b2Vec2 *)(b2Alloc(self->m_count * (int32)sizeof(b2Vec2)));
    memcpy(self->m_vertices, vertices, count * (int32)sizeof(b2Vec2));
    self->m_vertices[count] = self->m_vertices[0];
    self->m_prevVertex = self->m_vertices[self->m_count - 2];
    self->m_nextVertex = self->m_vertices[1];
    self->m_hasPrevVertex = true;
    self->m_hasNextVertex = true;
}
static void b2ChainShape_CreateChain(b2ChainShape *self, b2Vec2 *vertices, int32 count) {
    b2Assert((self->m_vertices == NULL && self->m_count == 0));
    b2Assert((count >= 2));
    for (int32 i = 1; i < count; ++i) {
        b2Assert((b2DistanceSquared(vertices[i - 1], vertices[i]) > 0.00499999989f * 0.00499999989f));
    }
    self->m_count = count;
    self->m_vertices = (b2Vec2 *)(b2Alloc(count * (int32)sizeof(b2Vec2)));
    memcpy(self->m_vertices, vertices, self->m_count * (int32)sizeof(b2Vec2));
    self->m_hasPrevVertex = false;
    self->m_hasNextVertex = false;
    b2Vec2_SetZero(&self->m_prevVertex);
    b2Vec2_SetZero(&self->m_nextVertex);
}
static b2Shape *b2ChainShape_Clone(b2Shape *self0, b2BlockAllocator *allocator) {
    b2ChainShape *self = (b2ChainShape *)self0;
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2ChainShape));
    b2ChainShape *clone = b2ChainShape_ctor((b2ChainShape *)mem);
    b2ChainShape_CreateChain(clone, self->m_vertices, self->m_count);
    clone->m_prevVertex = self->m_prevVertex;
    clone->m_nextVertex = self->m_nextVertex;
    clone->m_hasPrevVertex = self->m_hasPrevVertex;
    clone->m_hasNextVertex = self->m_hasNextVertex;
    return ((b2Shape *)clone);
}
static int32 b2ChainShape_GetChildCount(b2Shape *self0) {
    b2ChainShape *self = (b2ChainShape *)self0;
    return self->m_count - 1;
}
static void b2ChainShape_GetChildEdge(b2ChainShape *self, b2EdgeShape *edge, int32 index) {
    b2Assert((0 <= index && index < self->m_count - 1));
    ((b2Shape *)edge)->m_type = b2Shape_e_edge;
    ((b2Shape *)edge)->m_radius = ((b2Shape *)self)->m_radius;
    edge->m_vertex1 = self->m_vertices[index + 0];
    edge->m_vertex2 = self->m_vertices[index + 1];
    if (index > 0) {
        edge->m_vertex0 = self->m_vertices[index - 1];
        edge->m_hasVertex0 = true;
    } else {
        edge->m_vertex0 = self->m_prevVertex;
        edge->m_hasVertex0 = self->m_hasPrevVertex;
    }
    if (index < self->m_count - 2) {
        edge->m_vertex3 = self->m_vertices[index + 2];
        edge->m_hasVertex3 = true;
    } else {
        edge->m_vertex3 = self->m_nextVertex;
        edge->m_hasVertex3 = self->m_hasNextVertex;
    }
}
static bool b2ChainShape_TestPoint(b2Shape *self0, b2Transform xf, b2Vec2 p) {
    b2ChainShape *self = (b2ChainShape *)self0;
    ((void)xf);
    ((void)p);
    return false;
}
static bool b2ChainShape_RayCast(b2Shape *self0, b2RayCastOutput *output, b2RayCastInput input, b2Transform xf, int32 childIndex) {
    b2ChainShape *self = (b2ChainShape *)self0;
    b2Assert((childIndex < self->m_count));
    b2EdgeShape edgeShape;
    b2EdgeShape_ctor(&edgeShape);
    int32 i1 = childIndex;
    int32 i2 = childIndex + 1;
    if (i2 == self->m_count) {
        i2 = 0;
    }
    edgeShape.m_vertex1 = self->m_vertices[i1];
    edgeShape.m_vertex2 = self->m_vertices[i2];
    return ((b2Shape *)(&edgeShape))->vt->RayCast((b2Shape *)(&edgeShape), output, input, xf, 0);
}
static void b2ChainShape_ComputeAABB(b2Shape *self0, b2AABB *aabb, b2Transform xf, int32 childIndex) {
    b2ChainShape *self = (b2ChainShape *)self0;
    b2Assert((childIndex < self->m_count));
    int32 i1 = childIndex;
    int32 i2 = childIndex + 1;
    if (i2 == self->m_count) {
        i2 = 0;
    }
    b2Vec2 v1 = b2Mul_6(xf, self->m_vertices[i1]);
    b2Vec2 v2 = b2Mul_6(xf, self->m_vertices[i2]);
    aabb->lowerBound = b2Min_4(v1, v2);
    aabb->upperBound = b2Max_4(v1, v2);
}
static void b2ChainShape_ComputeMass(b2Shape *self0, b2MassData *massData, float32 density) {
    b2ChainShape *self = (b2ChainShape *)self0;
    ((void)density);
    massData->mass = 0.0f;
    b2Vec2_SetZero(&massData->center);
    massData->I = 0.0f;
}
static b2EdgeShape *b2EdgeShape_ctor(b2EdgeShape *self) {
    b2Shape_ctor_2((b2Shape *)self);
    ((b2Shape *)self)->vt = &b2EdgeShape_vt;
    ((b2Shape *)self)->m_type = b2Shape_e_edge;
    ((b2Shape *)self)->m_radius = (2.0f * 0.00499999989f);
    self->m_vertex0.x = 0.0f;
    self->m_vertex0.y = 0.0f;
    self->m_vertex3.x = 0.0f;
    self->m_vertex3.y = 0.0f;
    self->m_hasVertex0 = false;
    self->m_hasVertex3 = false;
    return self;
}
static void b2EdgeShape_Set(b2EdgeShape *self, b2Vec2 v1, b2Vec2 v2) {
    self->m_vertex1 = v1;
    self->m_vertex2 = v2;
    self->m_hasVertex0 = false;
    self->m_hasVertex3 = false;
}
static b2Shape *b2EdgeShape_Clone(b2Shape *self0, b2BlockAllocator *allocator) {
    b2EdgeShape *self = (b2EdgeShape *)self0;
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2EdgeShape));
    b2EdgeShape *clone = b2EdgeShape_ctor((b2EdgeShape *)mem);
    (*clone) = (*self);
    return ((b2Shape *)clone);
}
static int32 b2EdgeShape_GetChildCount(b2Shape *self0) {
    b2EdgeShape *self = (b2EdgeShape *)self0;
    return 1;
}
static bool b2EdgeShape_TestPoint(b2Shape *self0, b2Transform xf, b2Vec2 p) {
    b2EdgeShape *self = (b2EdgeShape *)self0;
    ((void)xf);
    ((void)p);
    return false;
}
static bool b2EdgeShape_RayCast(b2Shape *self0, b2RayCastOutput *output, b2RayCastInput input, b2Transform xf, int32 childIndex) {
    b2EdgeShape *self = (b2EdgeShape *)self0;
    ((void)childIndex);
    b2Vec2 p1 = b2MulT_4(xf.q, b2_sub(input.p1, xf.p));
    b2Vec2 p2 = b2MulT_4(xf.q, b2_sub(input.p2, xf.p));
    b2Vec2 d = b2_sub(p2, p1);
    b2Vec2 v1 = self->m_vertex1;
    b2Vec2 v2 = self->m_vertex2;
    b2Vec2 e = b2_sub(v2, v1);
    b2Vec2 normal = b2Vec2_make_2(e.y, -e.x);
    b2Vec2_Normalize(&normal);
    float32 numerator = b2Dot(normal, b2_sub(v1, p1));
    float32 denominator = b2Dot(normal, d);
    if (denominator == 0.0f) {
        return false;
    }
    float32 t = numerator / denominator;
    if (t < 0.0f || input.maxFraction < t) {
        return false;
    }
    b2Vec2 q = b2_add(p1, b2_mul(t, d));
    b2Vec2 r = b2_sub(v2, v1);
    float32 rr = b2Dot(r, r);
    if (rr == 0.0f) {
        return false;
    }
    float32 s = b2Dot(b2_sub(q, v1), r) / rr;
    if (s < 0.0f || 1.0f < s) {
        return false;
    }
    output->fraction = t;
    if (numerator > 0.0f) {
        output->normal = b2Vec2_neg((b2Vec2[1]){b2Mul_5(xf.q, normal)});
    } else {
        output->normal = b2Mul_5(xf.q, normal);
    }
    return true;
}
static void b2EdgeShape_ComputeAABB(b2Shape *self0, b2AABB *aabb, b2Transform xf, int32 childIndex) {
    b2EdgeShape *self = (b2EdgeShape *)self0;
    ((void)childIndex);
    b2Vec2 v1 = b2Mul_6(xf, self->m_vertex1);
    b2Vec2 v2 = b2Mul_6(xf, self->m_vertex2);
    b2Vec2 lower = b2Min_4(v1, v2);
    b2Vec2 upper = b2Max_4(v1, v2);
    b2Vec2 r = b2Vec2_make_2(((b2Shape *)self)->m_radius, ((b2Shape *)self)->m_radius);
    aabb->lowerBound = b2_sub(lower, r);
    aabb->upperBound = b2_add(upper, r);
}
static void b2EdgeShape_ComputeMass(b2Shape *self0, b2MassData *massData, float32 density) {
    b2EdgeShape *self = (b2EdgeShape *)self0;
    ((void)density);
    massData->mass = 0.0f;
    massData->center = b2_mul(0.5f, (b2_add(self->m_vertex1, self->m_vertex2)));
    massData->I = 0.0f;
}
static void b2EdgeShape_dtor(b2Shape *self0) {
    b2EdgeShape *self = (b2EdgeShape *)self0;
}
static b2CircleShape *b2CircleShape_ctor(b2CircleShape *self) {
    b2Shape_ctor_2((b2Shape *)self);
    ((b2Shape *)self)->vt = &b2CircleShape_vt;
    ((b2Shape *)self)->m_type = b2Shape_e_circle;
    ((b2Shape *)self)->m_radius = 0.0f;
    b2Vec2_SetZero(&self->m_p);
    return self;
}
static b2Shape *b2CircleShape_Clone(b2Shape *self0, b2BlockAllocator *allocator) {
    b2CircleShape *self = (b2CircleShape *)self0;
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2CircleShape));
    b2CircleShape *clone = b2CircleShape_ctor((b2CircleShape *)mem);
    (*clone) = (*self);
    return ((b2Shape *)clone);
}
static int32 b2CircleShape_GetChildCount(b2Shape *self0) {
    b2CircleShape *self = (b2CircleShape *)self0;
    return 1;
}
static bool b2CircleShape_TestPoint(b2Shape *self0, b2Transform transform, b2Vec2 p) {
    b2CircleShape *self = (b2CircleShape *)self0;
    b2Vec2 center = b2_add(transform.p, b2Mul_5(transform.q, self->m_p));
    b2Vec2 d = b2_sub(p, center);
    return b2Dot(d, d) <= ((b2Shape *)self)->m_radius * ((b2Shape *)self)->m_radius;
}
static bool b2CircleShape_RayCast(b2Shape *self0, b2RayCastOutput *output, b2RayCastInput input, b2Transform transform, int32 childIndex) {
    b2CircleShape *self = (b2CircleShape *)self0;
    ((void)childIndex);
    b2Vec2 position = b2_add(transform.p, b2Mul_5(transform.q, self->m_p));
    b2Vec2 s = b2_sub(input.p1, position);
    float32 b = b2Dot(s, s) - ((b2Shape *)self)->m_radius * ((b2Shape *)self)->m_radius;
    b2Vec2 r = b2_sub(input.p2, input.p1);
    float32 c = b2Dot(s, r);
    float32 rr = b2Dot(r, r);
    float32 sigma = c * c - rr * b;
    if (sigma < 0.0f || rr < 1.1920929E-7f) {
        return false;
    }
    float32 a = -(c + sqrtf(sigma));
    if (0.0f <= a && a <= input.maxFraction * rr) {
        a /= rr;
        output->fraction = a;
        output->normal = b2_add(s, b2_mul(a, r));
        b2Vec2_Normalize(&output->normal);
        return true;
    }
    return false;
}
static void b2CircleShape_ComputeAABB(b2Shape *self0, b2AABB *aabb, b2Transform transform, int32 childIndex) {
    b2CircleShape *self = (b2CircleShape *)self0;
    ((void)childIndex);
    b2Vec2 p = b2_add(transform.p, b2Mul_5(transform.q, self->m_p));
    b2Vec2_Set(&aabb->lowerBound, p.x - ((b2Shape *)self)->m_radius, p.y - ((b2Shape *)self)->m_radius);
    b2Vec2_Set(&aabb->upperBound, p.x + ((b2Shape *)self)->m_radius, p.y + ((b2Shape *)self)->m_radius);
}
static void b2CircleShape_ComputeMass(b2Shape *self0, b2MassData *massData, float32 density) {
    b2CircleShape *self = (b2CircleShape *)self0;
    massData->mass = density * 3.14159274f * ((b2Shape *)self)->m_radius * ((b2Shape *)self)->m_radius;
    massData->center = self->m_p;
    massData->I = massData->mass * (0.5f * ((b2Shape *)self)->m_radius * ((b2Shape *)self)->m_radius + b2Dot(self->m_p, self->m_p));
}
static void b2CircleShape_dtor(b2Shape *self0) {
    b2CircleShape *self = (b2CircleShape *)self0;
}
static b2PolygonShape *b2PolygonShape_ctor(b2PolygonShape *self) {
    b2Shape_ctor_2((b2Shape *)self);
    ((b2Shape *)self)->vt = &b2PolygonShape_vt;
    ((b2Shape *)self)->m_type = b2Shape_e_polygon;
    ((b2Shape *)self)->m_radius = (2.0f * 0.00499999989f);
    self->m_count = 0;
    b2Vec2_SetZero(&self->m_centroid);
    return self;
}
static b2Shape *b2PolygonShape_Clone(b2Shape *self0, b2BlockAllocator *allocator) {
    b2PolygonShape *self = (b2PolygonShape *)self0;
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2PolygonShape));
    b2PolygonShape *clone = b2PolygonShape_ctor((b2PolygonShape *)mem);
    (*clone) = (*self);
    return ((b2Shape *)clone);
}
static int32 b2PolygonShape_GetChildCount(b2Shape *self0) {
    b2PolygonShape *self = (b2PolygonShape *)self0;
    return 1;
}
static void b2PolygonShape_Set(b2PolygonShape *self, b2Vec2 *vertices, int32 count) {
    b2Assert((3 <= count && count <= 8));
    if (count < 3) {
        b2PolygonShape_SetAsBox(self, 1.0f, 1.0f);
        return;
    }
    int32 n = b2Min_3(count, 8);
    b2Vec2 ps[8];
    int32 tempCount = 0;
    for (int32 i = 0; i < n; ++i) {
        b2Vec2 v = vertices[i];
        bool unique = true;
        for (int32 j = 0; j < tempCount; ++j) {
            if (b2DistanceSquared(v, ps[j]) < ((0.5f * 0.00499999989f) * (0.5f * 0.00499999989f))) {
                unique = false;
                break;
            }
        }
        if (unique) {
            ps[tempCount++] = v;
        }
    }
    n = tempCount;
    if (n < 3) {
        b2Assert(false);
        b2PolygonShape_SetAsBox(self, 1.0f, 1.0f);
        return;
    }
    int32 i0 = 0;
    float32 x0 = ps[0].x;
    for (int32 i = 1; i < n; ++i) {
        float32 x = ps[i].x;
        if (x > x0 || (x == x0 && ps[i].y < ps[i0].y)) {
            i0 = i;
            x0 = x;
        }
    }
    int32 hull[8];
    int32 m = 0;
    int32 ih = i0;
    for (; ; ) {
        hull[m] = ih;
        int32 ie = 0;
        for (int32 j = 1; j < n; ++j) {
            if (ie == ih) {
                ie = j;
                continue;
            }
            b2Vec2 r = b2_sub(ps[ie], ps[hull[m]]);
            b2Vec2 v = b2_sub(ps[j], ps[hull[m]]);
            float32 c = b2Cross(r, v);
            if (c < 0.0f) {
                ie = j;
            }
            if (c == 0.0f && b2Vec2_LengthSquared(&v) > b2Vec2_LengthSquared(&r)) {
                ie = j;
            }
        }
        ++m;
        ih = ie;
        if (ie == i0) {
            break;
        }
    }
    if (m < 3) {
        b2Assert(false);
        b2PolygonShape_SetAsBox(self, 1.0f, 1.0f);
        return;
    }
    self->m_count = m;
    for (int32 i = 0; i < m; ++i) {
        self->m_vertices[i] = ps[hull[i]];
    }
    for (int32 i = 0; i < m; ++i) {
        int32 i1 = i;
        int32 i2 = i + 1 < m ? i + 1 : 0;
        b2Vec2 edge = b2_sub(self->m_vertices[i2], self->m_vertices[i1]);
        b2Assert((b2Vec2_LengthSquared(&edge) > 1.1920929E-7f * 1.1920929E-7f));
        self->m_normals[i] = b2Cross_2(edge, 1.0f);
        b2Vec2_Normalize(&self->m_normals[i]);
    }
    self->m_centroid = ComputeCentroid(self->m_vertices, m);
}
static void b2PolygonShape_SetAsBox(b2PolygonShape *self, float32 hx, float32 hy) {
    self->m_count = 4;
    b2Vec2_Set(&self->m_vertices[0], -hx, -hy);
    b2Vec2_Set(&self->m_vertices[1], hx, -hy);
    b2Vec2_Set(&self->m_vertices[2], hx, hy);
    b2Vec2_Set(&self->m_vertices[3], -hx, hy);
    b2Vec2_Set(&self->m_normals[0], 0.0f, -1.0f);
    b2Vec2_Set(&self->m_normals[1], 1.0f, 0.0f);
    b2Vec2_Set(&self->m_normals[2], 0.0f, 1.0f);
    b2Vec2_Set(&self->m_normals[3], -1.0f, 0.0f);
    b2Vec2_SetZero(&self->m_centroid);
}
static void b2PolygonShape_SetAsBox_2(b2PolygonShape *self, float32 hx, float32 hy, b2Vec2 center, float32 angle) {
    self->m_count = 4;
    b2Vec2_Set(&self->m_vertices[0], -hx, -hy);
    b2Vec2_Set(&self->m_vertices[1], hx, -hy);
    b2Vec2_Set(&self->m_vertices[2], hx, hy);
    b2Vec2_Set(&self->m_vertices[3], -hx, hy);
    b2Vec2_Set(&self->m_normals[0], 0.0f, -1.0f);
    b2Vec2_Set(&self->m_normals[1], 1.0f, 0.0f);
    b2Vec2_Set(&self->m_normals[2], 0.0f, 1.0f);
    b2Vec2_Set(&self->m_normals[3], -1.0f, 0.0f);
    self->m_centroid = center;
    b2Transform xf;
    xf.p = center;
    b2Rot_Set(&xf.q, angle);
    for (int32 i = 0; i < self->m_count; ++i) {
        self->m_vertices[i] = b2Mul_6(xf, self->m_vertices[i]);
        self->m_normals[i] = b2Mul_5(xf.q, self->m_normals[i]);
    }
}
static bool b2PolygonShape_TestPoint(b2Shape *self0, b2Transform xf, b2Vec2 p) {
    b2PolygonShape *self = (b2PolygonShape *)self0;
    b2Vec2 pLocal = b2MulT_4(xf.q, b2_sub(p, xf.p));
    for (int32 i = 0; i < self->m_count; ++i) {
        float32 dot = b2Dot(self->m_normals[i], b2_sub(pLocal, self->m_vertices[i]));
        if (dot > 0.0f) {
            return false;
        }
    }
    return true;
}
static bool b2PolygonShape_RayCast(b2Shape *self0, b2RayCastOutput *output, b2RayCastInput input, b2Transform xf, int32 childIndex) {
    b2PolygonShape *self = (b2PolygonShape *)self0;
    ((void)childIndex);
    b2Vec2 p1 = b2MulT_4(xf.q, b2_sub(input.p1, xf.p));
    b2Vec2 p2 = b2MulT_4(xf.q, b2_sub(input.p2, xf.p));
    b2Vec2 d = b2_sub(p2, p1);
    float32 lower = 0.0f;
    float32 upper = input.maxFraction;
    int32 index = -1;
    for (int32 i = 0; i < self->m_count; ++i) {
        float32 numerator = b2Dot(self->m_normals[i], b2_sub(self->m_vertices[i], p1));
        float32 denominator = b2Dot(self->m_normals[i], d);
        if (denominator == 0.0f) {
            if (numerator < 0.0f) {
                return false;
            }
        } else {
            if (denominator < 0.0f && numerator < lower * denominator) {
                lower = numerator / denominator;
                index = i;
            } else if (denominator > 0.0f && numerator < upper * denominator) {
                upper = numerator / denominator;
            }
        }
        if (upper < lower) {
            return false;
        }
    }
    b2Assert((0.0f <= lower && lower <= input.maxFraction));
    if (index >= 0) {
        output->fraction = lower;
        output->normal = b2Mul_5(xf.q, self->m_normals[index]);
        return true;
    }
    return false;
}
static void b2PolygonShape_ComputeAABB(b2Shape *self0, b2AABB *aabb, b2Transform xf, int32 childIndex) {
    b2PolygonShape *self = (b2PolygonShape *)self0;
    ((void)childIndex);
    b2Vec2 lower = b2Mul_6(xf, self->m_vertices[0]);
    b2Vec2 upper = lower;
    for (int32 i = 1; i < self->m_count; ++i) {
        b2Vec2 v = b2Mul_6(xf, self->m_vertices[i]);
        lower = b2Min_4(lower, v);
        upper = b2Max_4(upper, v);
    }
    b2Vec2 r = b2Vec2_make_2(((b2Shape *)self)->m_radius, ((b2Shape *)self)->m_radius);
    aabb->lowerBound = b2_sub(lower, r);
    aabb->upperBound = b2_add(upper, r);
}
static void b2PolygonShape_ComputeMass(b2Shape *self0, b2MassData *massData, float32 density) {
    b2PolygonShape *self = (b2PolygonShape *)self0;
    b2Assert((self->m_count >= 3));
    b2Vec2 center;
    b2Vec2_Set(&center, 0.0f, 0.0f);
    float32 area = 0.0f;
    float32 I = 0.0f;
    b2Vec2 s = b2Vec2_make_2(0.0f, 0.0f);
    for (int32 i = 0; i < self->m_count; ++i) {
        b2Vec2_addto(&s, self->m_vertices[i]);
    }
    b2Vec2_mulby(&s, 1.0f / self->m_count);
    float32 k_inv3 = 1.0f / 3.0f;
    for (int32 i = 0; i < self->m_count; ++i) {
        b2Vec2 e1 = b2_sub(self->m_vertices[i], s);
        b2Vec2 e2 = i + 1 < self->m_count ? b2_sub(self->m_vertices[i + 1], s) : b2_sub(self->m_vertices[0], s);
        float32 D = b2Cross(e1, e2);
        float32 triangleArea = 0.5f * D;
        area += triangleArea;
        b2Vec2_addto(&center, b2_mul(triangleArea * k_inv3, (b2_add(e1, e2))));
        float32 ex1 = e1.x;
        float32 ey1 = e1.y;
        float32 ex2 = e2.x;
        float32 ey2 = e2.y;
        float32 intx2 = ex1 * ex1 + ex2 * ex1 + ex2 * ex2;
        float32 inty2 = ey1 * ey1 + ey2 * ey1 + ey2 * ey2;
        I += (0.25f * k_inv3 * D) * (intx2 + inty2);
    }
    massData->mass = density * area;
    b2Assert((area > 1.1920929E-7f));
    b2Vec2_mulby(&center, 1.0f / area);
    massData->center = b2_add(center, s);
    massData->I = density * I;
    massData->I += massData->mass * (b2Dot(massData->center, massData->center) - b2Dot(center, center));
}
static int32 b2PolygonShape_GetVertexCount(b2PolygonShape *self) {
    return self->m_count;
}
static b2Vec2 b2PolygonShape_GetVertex(b2PolygonShape *self, int32 index) {
    b2Assert((0 <= index && index < self->m_count));
    return self->m_vertices[index];
}
static bool b2PolygonShape_Validate(b2PolygonShape *self) {
    for (int32 i = 0; i < self->m_count; ++i) {
        int32 i1 = i;
        int32 i2 = i < self->m_count - 1 ? i1 + 1 : 0;
        b2Vec2 p = self->m_vertices[i1];
        b2Vec2 e = b2_sub(self->m_vertices[i2], p);
        for (int32 j = 0; j < self->m_count; ++j) {
            if (j == i1 || j == i2) {
                continue;
            }
            b2Vec2 v = b2_sub(self->m_vertices[j], p);
            float32 c = b2Cross(e, v);
            if (c < 0.0f) {
                return false;
            }
        }
    }
    return true;
}
static void b2PolygonShape_dtor(b2Shape *self0) {
    b2PolygonShape *self = (b2PolygonShape *)self0;
}
static b2Vec2 ComputeCentroid(b2Vec2 *vs, int32 count) {
    b2Assert((count >= 3));
    b2Vec2 c;
    b2Vec2_Set(&c, 0.0f, 0.0f);
    float32 area = 0.0f;
    b2Vec2 pRef = b2Vec2_make_2(0.0f, 0.0f);
    float32 inv3 = 1.0f / 3.0f;
    for (int32 i = 0; i < count; ++i) {
        b2Vec2 p1 = pRef;
        b2Vec2 p2 = vs[i];
        b2Vec2 p3 = i + 1 < count ? vs[i + 1] : vs[0];
        b2Vec2 e1 = b2_sub(p2, p1);
        b2Vec2 e2 = b2_sub(p3, p1);
        float32 D = b2Cross(e1, e2);
        float32 triangleArea = 0.5f * D;
        area += triangleArea;
        b2Vec2_addto(&c, b2_mul(triangleArea * inv3, (b2_add(b2_add(p1, p2), p3))));
    }
    b2Assert((area > 1.1920929E-7f));
    b2Vec2_mulby(&c, 1.0f / area);
    return c;
}
static b2GrowableStack *b2GrowableStack_ctor(b2GrowableStack *self) {
    self->m_stack = self->m_array;
    self->m_count = 0;
    self->m_capacity = 256;
    return self;
}
static void b2GrowableStack_dtor(b2GrowableStack *self) {
    if (self->m_stack != self->m_array) {
        b2Free(self->m_stack);
        self->m_stack = NULL;
    }
}
static void b2GrowableStack_Push(b2GrowableStack *self, int element) {
    if (self->m_count == self->m_capacity) {
        int *old = self->m_stack;
        self->m_capacity *= 2;
        self->m_stack = (int *)(b2Alloc(self->m_capacity * (int32)sizeof(int)));
        memcpy(self->m_stack, old, self->m_count * (int32)sizeof(int));
        if (old != self->m_array) {
            b2Free(old);
        }
    }
    self->m_stack[self->m_count] = element;
    ++self->m_count;
}
static int b2GrowableStack_Pop(b2GrowableStack *self) {
    b2Assert((self->m_count > 0));
    --self->m_count;
    return self->m_stack[self->m_count];
}
static int32 b2GrowableStack_GetCount(b2GrowableStack *self) {
    return self->m_count;
}
static bool b2TreeNode_IsLeaf(b2TreeNode *self) {
    return self->child1 == (-1);
}
static b2DynamicTree *b2DynamicTree_ctor(b2DynamicTree *self) {
    self->m_root = (-1);
    self->m_nodeCapacity = 16;
    self->m_nodeCount = 0;
    self->m_nodes = (b2TreeNode *)(b2Alloc(self->m_nodeCapacity * (int32)sizeof(b2TreeNode)));
    memset(self->m_nodes, 0, self->m_nodeCapacity * (int32)sizeof(b2TreeNode));
    for (int32 i = 0; i < self->m_nodeCapacity - 1; ++i) {
        self->m_nodes[i].next = i + 1;
        self->m_nodes[i].height = -1;
    }
    self->m_nodes[self->m_nodeCapacity - 1].next = (-1);
    self->m_nodes[self->m_nodeCapacity - 1].height = -1;
    self->m_freeList = 0;
    self->m_path = 0;
    self->m_insertionCount = 0;
    return self;
}
static void b2DynamicTree_dtor(b2DynamicTree *self) {
    b2Free(self->m_nodes);
}
static int32 b2DynamicTree_CreateProxy(b2DynamicTree *self, b2AABB aabb, void *userData) {
    int32 proxyId = b2DynamicTree_AllocateNode(self);
    b2Vec2 r = b2Vec2_make_2(0.100000001f, 0.100000001f);
    self->m_nodes[proxyId].aabb.lowerBound = b2_sub(aabb.lowerBound, r);
    self->m_nodes[proxyId].aabb.upperBound = b2_add(aabb.upperBound, r);
    self->m_nodes[proxyId].userData = userData;
    self->m_nodes[proxyId].height = 0;
    b2DynamicTree_InsertLeaf(self, proxyId);
    return proxyId;
}
static void b2DynamicTree_DestroyProxy(b2DynamicTree *self, int32 proxyId) {
    b2Assert((0 <= proxyId && proxyId < self->m_nodeCapacity));
    b2Assert((b2TreeNode_IsLeaf(&self->m_nodes[proxyId])));
    b2DynamicTree_RemoveLeaf(self, proxyId);
    b2DynamicTree_FreeNode(self, proxyId);
}
static bool b2DynamicTree_MoveProxy(b2DynamicTree *self, int32 proxyId, b2AABB aabb, b2Vec2 displacement) {
    b2Assert((0 <= proxyId && proxyId < self->m_nodeCapacity));
    b2Assert((b2TreeNode_IsLeaf(&self->m_nodes[proxyId])));
    if (b2AABB_Contains(&self->m_nodes[proxyId].aabb, aabb)) {
        return false;
    }
    b2DynamicTree_RemoveLeaf(self, proxyId);
    b2AABB b = aabb;
    b2Vec2 r = b2Vec2_make_2(0.100000001f, 0.100000001f);
    b.lowerBound = b2_sub(b.lowerBound, r);
    b.upperBound = b2_add(b.upperBound, r);
    b2Vec2 d = b2_mul(2.0f, displacement);
    if (d.x < 0.0f) {
        b.lowerBound.x += d.x;
    } else {
        b.upperBound.x += d.x;
    }
    if (d.y < 0.0f) {
        b.lowerBound.y += d.y;
    } else {
        b.upperBound.y += d.y;
    }
    self->m_nodes[proxyId].aabb = b;
    b2DynamicTree_InsertLeaf(self, proxyId);
    return true;
}
static void *b2DynamicTree_GetUserData(b2DynamicTree *self, int32 proxyId) {
    b2Assert((0 <= proxyId && proxyId < self->m_nodeCapacity));
    return self->m_nodes[proxyId].userData;
}
static b2AABB b2DynamicTree_GetFatAABB(b2DynamicTree *self, int32 proxyId) {
    b2Assert((0 <= proxyId && proxyId < self->m_nodeCapacity));
    return self->m_nodes[proxyId].aabb;
}
static void b2DynamicTree_Query(b2DynamicTree *self, b2BroadPhase *callback, b2AABB aabb) {
    b2GrowableStack stack;
    b2GrowableStack_ctor(&stack);
    b2GrowableStack_Push(&stack, self->m_root);
    while (b2GrowableStack_GetCount(&stack) > 0) {
        int32 nodeId = b2GrowableStack_Pop(&stack);
        if (nodeId == (-1)) {
            continue;
        }
        b2TreeNode *node = self->m_nodes + nodeId;
        if (b2TestOverlap_2(node->aabb, aabb)) {
            if (b2TreeNode_IsLeaf(node)) {
                bool proceed = b2BroadPhase_QueryCallback(callback, nodeId);
                if (proceed == false) {
                    { b2GrowableStack_dtor(&stack); return; }
                }
            } else {
                b2GrowableStack_Push(&stack, node->child1);
                b2GrowableStack_Push(&stack, node->child2);
            }
        }
    }
    b2GrowableStack_dtor(&stack);
}
static void b2DynamicTree_Query_2(b2DynamicTree *self, b2WorldQueryWrapper *callback, b2AABB aabb) {
    b2GrowableStack stack;
    b2GrowableStack_ctor(&stack);
    b2GrowableStack_Push(&stack, self->m_root);
    while (b2GrowableStack_GetCount(&stack) > 0) {
        int32 nodeId = b2GrowableStack_Pop(&stack);
        if (nodeId == (-1)) {
            continue;
        }
        b2TreeNode *node = self->m_nodes + nodeId;
        if (b2TestOverlap_2(node->aabb, aabb)) {
            if (b2TreeNode_IsLeaf(node)) {
                bool proceed = b2WorldQueryWrapper_QueryCallback(callback, nodeId);
                if (proceed == false) {
                    { b2GrowableStack_dtor(&stack); return; }
                }
            } else {
                b2GrowableStack_Push(&stack, node->child1);
                b2GrowableStack_Push(&stack, node->child2);
            }
        }
    }
    b2GrowableStack_dtor(&stack);
}
static void b2DynamicTree_RayCast(b2DynamicTree *self, b2WorldRayCastWrapper *callback, b2RayCastInput input) {
    b2Vec2 p1 = input.p1;
    b2Vec2 p2 = input.p2;
    b2Vec2 r = b2_sub(p2, p1);
    b2Assert((b2Vec2_LengthSquared(&r) > 0.0f));
    b2Vec2_Normalize(&r);
    b2Vec2 v = b2Cross_3(1.0f, r);
    b2Vec2 abs_v = b2Abs_4(v);
    float32 maxFraction = input.maxFraction;
    b2AABB segmentAABB;
    {
        b2Vec2 t = b2_add(p1, b2_mul(maxFraction, (b2_sub(p2, p1))));
        segmentAABB.lowerBound = b2Min_4(p1, t);
        segmentAABB.upperBound = b2Max_4(p1, t);
    }
    b2GrowableStack stack;
    b2GrowableStack_ctor(&stack);
    b2GrowableStack_Push(&stack, self->m_root);
    while (b2GrowableStack_GetCount(&stack) > 0) {
        int32 nodeId = b2GrowableStack_Pop(&stack);
        if (nodeId == (-1)) {
            continue;
        }
        b2TreeNode *node = self->m_nodes + nodeId;
        if (b2TestOverlap_2(node->aabb, segmentAABB) == false) {
            continue;
        }
        b2Vec2 c = b2AABB_GetCenter(&node->aabb);
        b2Vec2 h = b2AABB_GetExtents(&node->aabb);
        float32 separation = b2Abs(b2Dot(v, b2_sub(p1, c))) - b2Dot(abs_v, h);
        if (separation > 0.0f) {
            continue;
        }
        if (b2TreeNode_IsLeaf(node)) {
            b2RayCastInput subInput;
            subInput.p1 = input.p1;
            subInput.p2 = input.p2;
            subInput.maxFraction = maxFraction;
            float32 value = b2WorldRayCastWrapper_RayCastCallback(callback, subInput, nodeId);
            if (value == 0.0f) {
                { b2GrowableStack_dtor(&stack); return; }
            }
            if (value > 0.0f) {
                maxFraction = value;
                b2Vec2 t = b2_add(p1, b2_mul(maxFraction, (b2_sub(p2, p1))));
                segmentAABB.lowerBound = b2Min_4(p1, t);
                segmentAABB.upperBound = b2Max_4(p1, t);
            }
        } else {
            b2GrowableStack_Push(&stack, node->child1);
            b2GrowableStack_Push(&stack, node->child2);
        }
    }
    b2GrowableStack_dtor(&stack);
}
static void b2DynamicTree_ShiftOrigin(b2DynamicTree *self, b2Vec2 newOrigin) {
    for (int32 i = 0; i < self->m_nodeCapacity; ++i) {
        b2Vec2_subfrom(&self->m_nodes[i].aabb.lowerBound, newOrigin);
        b2Vec2_subfrom(&self->m_nodes[i].aabb.upperBound, newOrigin);
    }
}
static int32 b2DynamicTree_AllocateNode(b2DynamicTree *self) {
    if (self->m_freeList == (-1)) {
        b2Assert((self->m_nodeCount == self->m_nodeCapacity));
        b2TreeNode *oldNodes = self->m_nodes;
        self->m_nodeCapacity *= 2;
        self->m_nodes = (b2TreeNode *)(b2Alloc(self->m_nodeCapacity * (int32)sizeof(b2TreeNode)));
        memcpy(self->m_nodes, oldNodes, self->m_nodeCount * (int32)sizeof(b2TreeNode));
        b2Free(oldNodes);
        for (int32 i = self->m_nodeCount; i < self->m_nodeCapacity - 1; ++i) {
            self->m_nodes[i].next = i + 1;
            self->m_nodes[i].height = -1;
        }
        self->m_nodes[self->m_nodeCapacity - 1].next = (-1);
        self->m_nodes[self->m_nodeCapacity - 1].height = -1;
        self->m_freeList = self->m_nodeCount;
    }
    int32 nodeId = self->m_freeList;
    self->m_freeList = self->m_nodes[nodeId].next;
    self->m_nodes[nodeId].parent = (-1);
    self->m_nodes[nodeId].child1 = (-1);
    self->m_nodes[nodeId].child2 = (-1);
    self->m_nodes[nodeId].height = 0;
    self->m_nodes[nodeId].userData = NULL;
    ++self->m_nodeCount;
    return nodeId;
}
static void b2DynamicTree_FreeNode(b2DynamicTree *self, int32 nodeId) {
    b2Assert((0 <= nodeId && nodeId < self->m_nodeCapacity));
    b2Assert((0 < self->m_nodeCount));
    self->m_nodes[nodeId].next = self->m_freeList;
    self->m_nodes[nodeId].height = -1;
    self->m_freeList = nodeId;
    --self->m_nodeCount;
}
static void b2DynamicTree_InsertLeaf(b2DynamicTree *self, int32 leaf) {
    ++self->m_insertionCount;
    if (self->m_root == (-1)) {
        self->m_root = leaf;
        self->m_nodes[self->m_root].parent = (-1);
        return;
    }
    b2AABB leafAABB = self->m_nodes[leaf].aabb;
    int32 index = self->m_root;
    while (b2TreeNode_IsLeaf(&self->m_nodes[index]) == false) {
        int32 child1 = self->m_nodes[index].child1;
        int32 child2 = self->m_nodes[index].child2;
        float32 area = b2AABB_GetPerimeter(&self->m_nodes[index].aabb);
        b2AABB combinedAABB;
        b2AABB_Combine_2(&combinedAABB, self->m_nodes[index].aabb, leafAABB);
        float32 combinedArea = b2AABB_GetPerimeter(&combinedAABB);
        float32 cost = 2.0f * combinedArea;
        float32 inheritanceCost = 2.0f * (combinedArea - area);
        float32 cost1;
        if (b2TreeNode_IsLeaf(&self->m_nodes[child1])) {
            b2AABB aabb;
            b2AABB_Combine_2(&aabb, leafAABB, self->m_nodes[child1].aabb);
            cost1 = b2AABB_GetPerimeter(&aabb) + inheritanceCost;
        } else {
            b2AABB aabb;
            b2AABB_Combine_2(&aabb, leafAABB, self->m_nodes[child1].aabb);
            float32 oldArea = b2AABB_GetPerimeter(&self->m_nodes[child1].aabb);
            float32 newArea = b2AABB_GetPerimeter(&aabb);
            cost1 = (newArea - oldArea) + inheritanceCost;
        }
        float32 cost2;
        if (b2TreeNode_IsLeaf(&self->m_nodes[child2])) {
            b2AABB aabb;
            b2AABB_Combine_2(&aabb, leafAABB, self->m_nodes[child2].aabb);
            cost2 = b2AABB_GetPerimeter(&aabb) + inheritanceCost;
        } else {
            b2AABB aabb;
            b2AABB_Combine_2(&aabb, leafAABB, self->m_nodes[child2].aabb);
            float32 oldArea = b2AABB_GetPerimeter(&self->m_nodes[child2].aabb);
            float32 newArea = b2AABB_GetPerimeter(&aabb);
            cost2 = newArea - oldArea + inheritanceCost;
        }
        if (cost < cost1 && cost < cost2) {
            break;
        }
        if (cost1 < cost2) {
            index = child1;
        } else {
            index = child2;
        }
    }
    int32 sibling = index;
    int32 oldParent = self->m_nodes[sibling].parent;
    int32 newParent = b2DynamicTree_AllocateNode(self);
    self->m_nodes[newParent].parent = oldParent;
    self->m_nodes[newParent].userData = NULL;
    b2AABB_Combine_2(&self->m_nodes[newParent].aabb, leafAABB, self->m_nodes[sibling].aabb);
    self->m_nodes[newParent].height = self->m_nodes[sibling].height + 1;
    if (oldParent != (-1)) {
        if (self->m_nodes[oldParent].child1 == sibling) {
            self->m_nodes[oldParent].child1 = newParent;
        } else {
            self->m_nodes[oldParent].child2 = newParent;
        }
        self->m_nodes[newParent].child1 = sibling;
        self->m_nodes[newParent].child2 = leaf;
        self->m_nodes[sibling].parent = newParent;
        self->m_nodes[leaf].parent = newParent;
    } else {
        self->m_nodes[newParent].child1 = sibling;
        self->m_nodes[newParent].child2 = leaf;
        self->m_nodes[sibling].parent = newParent;
        self->m_nodes[leaf].parent = newParent;
        self->m_root = newParent;
    }
    index = self->m_nodes[leaf].parent;
    while (index != (-1)) {
        index = b2DynamicTree_Balance(self, index);
        int32 child1 = self->m_nodes[index].child1;
        int32 child2 = self->m_nodes[index].child2;
        b2Assert((child1 != (-1)));
        b2Assert((child2 != (-1)));
        self->m_nodes[index].height = 1 + b2Max_3(self->m_nodes[child1].height, self->m_nodes[child2].height);
        b2AABB_Combine_2(&self->m_nodes[index].aabb, self->m_nodes[child1].aabb, self->m_nodes[child2].aabb);
        index = self->m_nodes[index].parent;
    }
}
static void b2DynamicTree_RemoveLeaf(b2DynamicTree *self, int32 leaf) {
    if (leaf == self->m_root) {
        self->m_root = (-1);
        return;
    }
    int32 parent = self->m_nodes[leaf].parent;
    int32 grandParent = self->m_nodes[parent].parent;
    int32 sibling;
    if (self->m_nodes[parent].child1 == leaf) {
        sibling = self->m_nodes[parent].child2;
    } else {
        sibling = self->m_nodes[parent].child1;
    }
    if (grandParent != (-1)) {
        if (self->m_nodes[grandParent].child1 == parent) {
            self->m_nodes[grandParent].child1 = sibling;
        } else {
            self->m_nodes[grandParent].child2 = sibling;
        }
        self->m_nodes[sibling].parent = grandParent;
        b2DynamicTree_FreeNode(self, parent);
        int32 index = grandParent;
        while (index != (-1)) {
            index = b2DynamicTree_Balance(self, index);
            int32 child1 = self->m_nodes[index].child1;
            int32 child2 = self->m_nodes[index].child2;
            b2AABB_Combine_2(&self->m_nodes[index].aabb, self->m_nodes[child1].aabb, self->m_nodes[child2].aabb);
            self->m_nodes[index].height = 1 + b2Max_3(self->m_nodes[child1].height, self->m_nodes[child2].height);
            index = self->m_nodes[index].parent;
        }
    } else {
        self->m_root = sibling;
        self->m_nodes[sibling].parent = (-1);
        b2DynamicTree_FreeNode(self, parent);
    }
}
static int32 b2DynamicTree_Balance(b2DynamicTree *self, int32 iA) {
    b2Assert((iA != (-1)));
    b2TreeNode *A = self->m_nodes + iA;
    if (b2TreeNode_IsLeaf(A) || A->height < 2) {
        return iA;
    }
    int32 iB = A->child1;
    int32 iC = A->child2;
    b2Assert((0 <= iB && iB < self->m_nodeCapacity));
    b2Assert((0 <= iC && iC < self->m_nodeCapacity));
    b2TreeNode *B = self->m_nodes + iB;
    b2TreeNode *C = self->m_nodes + iC;
    int32 balance = C->height - B->height;
    if (balance > 1) {
        int32 iF = C->child1;
        int32 iG = C->child2;
        b2TreeNode *F = self->m_nodes + iF;
        b2TreeNode *G = self->m_nodes + iG;
        b2Assert((0 <= iF && iF < self->m_nodeCapacity));
        b2Assert((0 <= iG && iG < self->m_nodeCapacity));
        C->child1 = iA;
        C->parent = A->parent;
        A->parent = iC;
        if (C->parent != (-1)) {
            if (self->m_nodes[C->parent].child1 == iA) {
                self->m_nodes[C->parent].child1 = iC;
            } else {
                b2Assert((self->m_nodes[C->parent].child2 == iA));
                self->m_nodes[C->parent].child2 = iC;
            }
        } else {
            self->m_root = iC;
        }
        if (F->height > G->height) {
            C->child2 = iF;
            A->child2 = iG;
            G->parent = iA;
            b2AABB_Combine_2(&A->aabb, B->aabb, G->aabb);
            b2AABB_Combine_2(&C->aabb, A->aabb, F->aabb);
            A->height = 1 + b2Max_3(B->height, G->height);
            C->height = 1 + b2Max_3(A->height, F->height);
        } else {
            C->child2 = iG;
            A->child2 = iF;
            F->parent = iA;
            b2AABB_Combine_2(&A->aabb, B->aabb, F->aabb);
            b2AABB_Combine_2(&C->aabb, A->aabb, G->aabb);
            A->height = 1 + b2Max_3(B->height, F->height);
            C->height = 1 + b2Max_3(A->height, G->height);
        }
        return iC;
    }
    if (balance < -1) {
        int32 iD = B->child1;
        int32 iE = B->child2;
        b2TreeNode *D = self->m_nodes + iD;
        b2TreeNode *E = self->m_nodes + iE;
        b2Assert((0 <= iD && iD < self->m_nodeCapacity));
        b2Assert((0 <= iE && iE < self->m_nodeCapacity));
        B->child1 = iA;
        B->parent = A->parent;
        A->parent = iB;
        if (B->parent != (-1)) {
            if (self->m_nodes[B->parent].child1 == iA) {
                self->m_nodes[B->parent].child1 = iB;
            } else {
                b2Assert((self->m_nodes[B->parent].child2 == iA));
                self->m_nodes[B->parent].child2 = iB;
            }
        } else {
            self->m_root = iB;
        }
        if (D->height > E->height) {
            B->child2 = iD;
            A->child1 = iE;
            E->parent = iA;
            b2AABB_Combine_2(&A->aabb, C->aabb, E->aabb);
            b2AABB_Combine_2(&B->aabb, A->aabb, D->aabb);
            A->height = 1 + b2Max_3(C->height, E->height);
            B->height = 1 + b2Max_3(A->height, D->height);
        } else {
            B->child2 = iE;
            A->child1 = iD;
            D->parent = iA;
            b2AABB_Combine_2(&A->aabb, C->aabb, D->aabb);
            b2AABB_Combine_2(&B->aabb, A->aabb, E->aabb);
            A->height = 1 + b2Max_3(C->height, D->height);
            B->height = 1 + b2Max_3(A->height, E->height);
        }
        return iB;
    }
    return iA;
}
static b2BroadPhase *b2BroadPhase_ctor(b2BroadPhase *self) {
    b2DynamicTree_ctor(&self->m_tree);
    self->m_proxyCount = 0;
    self->m_pairCapacity = 16;
    self->m_pairCount = 0;
    self->m_pairBuffer = (b2Pair *)(b2Alloc(self->m_pairCapacity * (int32)sizeof(b2Pair)));
    self->m_moveCapacity = 16;
    self->m_moveCount = 0;
    self->m_moveBuffer = (int32 *)(b2Alloc(self->m_moveCapacity * (int32)sizeof(int32)));
    return self;
}
static void b2BroadPhase_dtor(b2BroadPhase *self) {
    b2Free(self->m_moveBuffer);
    b2Free(self->m_pairBuffer);
    b2DynamicTree_dtor(&self->m_tree);
}
static int32 b2BroadPhase_CreateProxy(b2BroadPhase *self, b2AABB aabb, void *userData) {
    int32 proxyId = b2DynamicTree_CreateProxy(&self->m_tree, aabb, userData);
    ++self->m_proxyCount;
    b2BroadPhase_BufferMove(self, proxyId);
    return proxyId;
}
static void b2BroadPhase_DestroyProxy(b2BroadPhase *self, int32 proxyId) {
    b2BroadPhase_UnBufferMove(self, proxyId);
    --self->m_proxyCount;
    b2DynamicTree_DestroyProxy(&self->m_tree, proxyId);
}
static void b2BroadPhase_MoveProxy(b2BroadPhase *self, int32 proxyId, b2AABB aabb, b2Vec2 displacement) {
    bool buffer = b2DynamicTree_MoveProxy(&self->m_tree, proxyId, aabb, displacement);
    if (buffer) {
        b2BroadPhase_BufferMove(self, proxyId);
    }
}
static void b2BroadPhase_TouchProxy(b2BroadPhase *self, int32 proxyId) {
    b2BroadPhase_BufferMove(self, proxyId);
}
static void *b2BroadPhase_GetUserData(b2BroadPhase *self, int32 proxyId) {
    return b2DynamicTree_GetUserData(&self->m_tree, proxyId);
}
static bool b2BroadPhase_TestOverlap(b2BroadPhase *self, int32 proxyIdA, int32 proxyIdB) {
    b2AABB aabbA = b2DynamicTree_GetFatAABB(&self->m_tree, proxyIdA);
    b2AABB aabbB = b2DynamicTree_GetFatAABB(&self->m_tree, proxyIdB);
    return b2TestOverlap_2(aabbA, aabbB);
}
static void b2BroadPhase_UpdatePairs(b2BroadPhase *self, b2ContactManager *callback) {
    self->m_pairCount = 0;
    for (int32 i = 0; i < self->m_moveCount; ++i) {
        self->m_queryProxyId = self->m_moveBuffer[i];
        if (self->m_queryProxyId == b2BroadPhase_e_nullProxy) {
            continue;
        }
        b2AABB fatAABB = b2DynamicTree_GetFatAABB(&self->m_tree, self->m_queryProxyId);
        b2DynamicTree_Query(&self->m_tree, self, fatAABB);
    }
    self->m_moveCount = 0;
    qsort(self->m_pairBuffer, (size_t)self->m_pairCount, sizeof(b2Pair), b2PairOrder);
    int32 i = 0;
    while (i < self->m_pairCount) {
        b2Pair *primaryPair = self->m_pairBuffer + i;
        void *userDataA = b2DynamicTree_GetUserData(&self->m_tree, primaryPair->proxyIdA);
        void *userDataB = b2DynamicTree_GetUserData(&self->m_tree, primaryPair->proxyIdB);
        b2ContactManager_AddPair(callback, userDataA, userDataB);
        ++i;
        while (i < self->m_pairCount) {
            b2Pair *pair = self->m_pairBuffer + i;
            if (pair->proxyIdA != primaryPair->proxyIdA || pair->proxyIdB != primaryPair->proxyIdB) {
                break;
            }
            ++i;
        }
    }
}
static void b2BroadPhase_Query(b2BroadPhase *self, b2WorldQueryWrapper *callback, b2AABB aabb) {
    b2DynamicTree_Query_2(&self->m_tree, callback, aabb);
}
static void b2BroadPhase_RayCast(b2BroadPhase *self, b2WorldRayCastWrapper *callback, b2RayCastInput input) {
    b2DynamicTree_RayCast(&self->m_tree, callback, input);
}
static void b2BroadPhase_ShiftOrigin(b2BroadPhase *self, b2Vec2 newOrigin) {
    b2DynamicTree_ShiftOrigin(&self->m_tree, newOrigin);
}
static void b2BroadPhase_BufferMove(b2BroadPhase *self, int32 proxyId) {
    if (self->m_moveCount == self->m_moveCapacity) {
        int32 *oldBuffer = self->m_moveBuffer;
        self->m_moveCapacity *= 2;
        self->m_moveBuffer = (int32 *)(b2Alloc(self->m_moveCapacity * (int32)sizeof(int32)));
        memcpy(self->m_moveBuffer, oldBuffer, self->m_moveCount * (int32)sizeof(int32));
        b2Free(oldBuffer);
    }
    self->m_moveBuffer[self->m_moveCount] = proxyId;
    ++self->m_moveCount;
}
static void b2BroadPhase_UnBufferMove(b2BroadPhase *self, int32 proxyId) {
    for (int32 i = 0; i < self->m_moveCount; ++i) {
        if (self->m_moveBuffer[i] == proxyId) {
            self->m_moveBuffer[i] = b2BroadPhase_e_nullProxy;
        }
    }
}
static bool b2BroadPhase_QueryCallback(b2BroadPhase *self, int32 proxyId) {
    if (proxyId == self->m_queryProxyId) {
        return true;
    }
    if (self->m_pairCount == self->m_pairCapacity) {
        b2Pair *oldBuffer = self->m_pairBuffer;
        self->m_pairCapacity *= 2;
        self->m_pairBuffer = (b2Pair *)(b2Alloc(self->m_pairCapacity * (int32)sizeof(b2Pair)));
        memcpy(self->m_pairBuffer, oldBuffer, self->m_pairCount * (int32)sizeof(b2Pair));
        b2Free(oldBuffer);
    }
    self->m_pairBuffer[self->m_pairCount].proxyIdA = b2Min_3(proxyId, self->m_queryProxyId);
    self->m_pairBuffer[self->m_pairCount].proxyIdB = b2Max_3(proxyId, self->m_queryProxyId);
    ++self->m_pairCount;
    return true;
}
static bool b2PairLessThan(b2Pair pair1, b2Pair pair2) {
    if (pair1.proxyIdA < pair2.proxyIdA) {
        return true;
    }
    if (pair1.proxyIdA == pair2.proxyIdA) {
        return pair1.proxyIdB < pair2.proxyIdB;
    }
    return false;
}
static void b2EPCollider_Collide(b2EPCollider *self, b2Manifold *manifold, b2EdgeShape *edgeA, b2Transform xfA, b2PolygonShape *polygonB, b2Transform xfB) {
    self->m_xf = b2MulT_6(xfA, xfB);
    self->m_centroidB = b2Mul_6(self->m_xf, polygonB->m_centroid);
    self->m_v0 = edgeA->m_vertex0;
    self->m_v1 = edgeA->m_vertex1;
    self->m_v2 = edgeA->m_vertex2;
    self->m_v3 = edgeA->m_vertex3;
    bool hasVertex0 = edgeA->m_hasVertex0;
    bool hasVertex3 = edgeA->m_hasVertex3;
    b2Vec2 edge1 = b2_sub(self->m_v2, self->m_v1);
    b2Vec2_Normalize(&edge1);
    b2Vec2_Set(&self->m_normal1, edge1.y, -edge1.x);
    float32 offset1 = b2Dot(self->m_normal1, b2_sub(self->m_centroidB, self->m_v1));
    float32 offset0 = 0.0f;
    float32 offset2 = 0.0f;
    bool convex1 = false;
    bool convex2 = false;
    if (hasVertex0) {
        b2Vec2 edge0 = b2_sub(self->m_v1, self->m_v0);
        b2Vec2_Normalize(&edge0);
        b2Vec2_Set(&self->m_normal0, edge0.y, -edge0.x);
        convex1 = b2Cross(edge0, edge1) >= 0.0f;
        offset0 = b2Dot(self->m_normal0, b2_sub(self->m_centroidB, self->m_v0));
    }
    if (hasVertex3) {
        b2Vec2 edge2 = b2_sub(self->m_v3, self->m_v2);
        b2Vec2_Normalize(&edge2);
        b2Vec2_Set(&self->m_normal2, edge2.y, -edge2.x);
        convex2 = b2Cross(edge1, edge2) > 0.0f;
        offset2 = b2Dot(self->m_normal2, b2_sub(self->m_centroidB, self->m_v2));
    }
    if (hasVertex0 && hasVertex3) {
        if (convex1 && convex2) {
            self->m_front = offset0 >= 0.0f || offset1 >= 0.0f || offset2 >= 0.0f;
            if (self->m_front) {
                self->m_normal = self->m_normal1;
                self->m_lowerLimit = self->m_normal0;
                self->m_upperLimit = self->m_normal2;
            } else {
                self->m_normal = b2Vec2_neg(&self->m_normal1);
                self->m_lowerLimit = b2Vec2_neg(&self->m_normal1);
                self->m_upperLimit = b2Vec2_neg(&self->m_normal1);
            }
        } else if (convex1) {
            self->m_front = offset0 >= 0.0f || (offset1 >= 0.0f && offset2 >= 0.0f);
            if (self->m_front) {
                self->m_normal = self->m_normal1;
                self->m_lowerLimit = self->m_normal0;
                self->m_upperLimit = self->m_normal1;
            } else {
                self->m_normal = b2Vec2_neg(&self->m_normal1);
                self->m_lowerLimit = b2Vec2_neg(&self->m_normal2);
                self->m_upperLimit = b2Vec2_neg(&self->m_normal1);
            }
        } else if (convex2) {
            self->m_front = offset2 >= 0.0f || (offset0 >= 0.0f && offset1 >= 0.0f);
            if (self->m_front) {
                self->m_normal = self->m_normal1;
                self->m_lowerLimit = self->m_normal1;
                self->m_upperLimit = self->m_normal2;
            } else {
                self->m_normal = b2Vec2_neg(&self->m_normal1);
                self->m_lowerLimit = b2Vec2_neg(&self->m_normal1);
                self->m_upperLimit = b2Vec2_neg(&self->m_normal0);
            }
        } else {
            self->m_front = offset0 >= 0.0f && offset1 >= 0.0f && offset2 >= 0.0f;
            if (self->m_front) {
                self->m_normal = self->m_normal1;
                self->m_lowerLimit = self->m_normal1;
                self->m_upperLimit = self->m_normal1;
            } else {
                self->m_normal = b2Vec2_neg(&self->m_normal1);
                self->m_lowerLimit = b2Vec2_neg(&self->m_normal2);
                self->m_upperLimit = b2Vec2_neg(&self->m_normal0);
            }
        }
    } else if (hasVertex0) {
        if (convex1) {
            self->m_front = offset0 >= 0.0f || offset1 >= 0.0f;
            if (self->m_front) {
                self->m_normal = self->m_normal1;
                self->m_lowerLimit = self->m_normal0;
                self->m_upperLimit = b2Vec2_neg(&self->m_normal1);
            } else {
                self->m_normal = b2Vec2_neg(&self->m_normal1);
                self->m_lowerLimit = self->m_normal1;
                self->m_upperLimit = b2Vec2_neg(&self->m_normal1);
            }
        } else {
            self->m_front = offset0 >= 0.0f && offset1 >= 0.0f;
            if (self->m_front) {
                self->m_normal = self->m_normal1;
                self->m_lowerLimit = self->m_normal1;
                self->m_upperLimit = b2Vec2_neg(&self->m_normal1);
            } else {
                self->m_normal = b2Vec2_neg(&self->m_normal1);
                self->m_lowerLimit = self->m_normal1;
                self->m_upperLimit = b2Vec2_neg(&self->m_normal0);
            }
        }
    } else if (hasVertex3) {
        if (convex2) {
            self->m_front = offset1 >= 0.0f || offset2 >= 0.0f;
            if (self->m_front) {
                self->m_normal = self->m_normal1;
                self->m_lowerLimit = b2Vec2_neg(&self->m_normal1);
                self->m_upperLimit = self->m_normal2;
            } else {
                self->m_normal = b2Vec2_neg(&self->m_normal1);
                self->m_lowerLimit = b2Vec2_neg(&self->m_normal1);
                self->m_upperLimit = self->m_normal1;
            }
        } else {
            self->m_front = offset1 >= 0.0f && offset2 >= 0.0f;
            if (self->m_front) {
                self->m_normal = self->m_normal1;
                self->m_lowerLimit = b2Vec2_neg(&self->m_normal1);
                self->m_upperLimit = self->m_normal1;
            } else {
                self->m_normal = b2Vec2_neg(&self->m_normal1);
                self->m_lowerLimit = b2Vec2_neg(&self->m_normal2);
                self->m_upperLimit = self->m_normal1;
            }
        }
    } else {
        self->m_front = offset1 >= 0.0f;
        if (self->m_front) {
            self->m_normal = self->m_normal1;
            self->m_lowerLimit = b2Vec2_neg(&self->m_normal1);
            self->m_upperLimit = b2Vec2_neg(&self->m_normal1);
        } else {
            self->m_normal = b2Vec2_neg(&self->m_normal1);
            self->m_lowerLimit = self->m_normal1;
            self->m_upperLimit = self->m_normal1;
        }
    }
    self->m_polygonB.count = polygonB->m_count;
    for (int32 i = 0; i < polygonB->m_count; ++i) {
        self->m_polygonB.vertices[i] = b2Mul_6(self->m_xf, polygonB->m_vertices[i]);
        self->m_polygonB.normals[i] = b2Mul_5(self->m_xf.q, polygonB->m_normals[i]);
    }
    self->m_radius = 2.0f * (2.0f * 0.00499999989f);
    manifold->pointCount = 0;
    b2EPAxis edgeAxis = b2EPCollider_ComputeEdgeSeparation(self);
    if (edgeAxis.type == b2EPAxis_e_unknown) {
        return;
    }
    if (edgeAxis.separation > self->m_radius) {
        return;
    }
    b2EPAxis polygonAxis = b2EPCollider_ComputePolygonSeparation(self);
    if (polygonAxis.type != b2EPAxis_e_unknown && polygonAxis.separation > self->m_radius) {
        return;
    }
    float32 k_relativeTol = 0.980000019f;
    float32 k_absoluteTol = 0.00100000005f;
    b2EPAxis primaryAxis;
    if (polygonAxis.type == b2EPAxis_e_unknown) {
        primaryAxis = edgeAxis;
    } else if (polygonAxis.separation > k_relativeTol * edgeAxis.separation + k_absoluteTol) {
        primaryAxis = polygonAxis;
    } else {
        primaryAxis = edgeAxis;
    }
    b2ClipVertex ie[2];
    b2ReferenceFace rf;
    if (primaryAxis.type == b2EPAxis_e_edgeA) {
        manifold->type = b2Manifold_e_faceA;
        int32 bestIndex = 0;
        float32 bestValue = b2Dot(self->m_normal, self->m_polygonB.normals[0]);
        for (int32 i = 1; i < self->m_polygonB.count; ++i) {
            float32 value = b2Dot(self->m_normal, self->m_polygonB.normals[i]);
            if (value < bestValue) {
                bestValue = value;
                bestIndex = i;
            }
        }
        int32 i1 = bestIndex;
        int32 i2 = i1 + 1 < self->m_polygonB.count ? i1 + 1 : 0;
        ie[0].v = self->m_polygonB.vertices[i1];
        ie[0].id.cf.indexA = 0;
        ie[0].id.cf.indexB = (uint8)i1;
        ie[0].id.cf.typeA = b2ContactFeature_e_face;
        ie[0].id.cf.typeB = b2ContactFeature_e_vertex;
        ie[1].v = self->m_polygonB.vertices[i2];
        ie[1].id.cf.indexA = 0;
        ie[1].id.cf.indexB = (uint8)i2;
        ie[1].id.cf.typeA = b2ContactFeature_e_face;
        ie[1].id.cf.typeB = b2ContactFeature_e_vertex;
        if (self->m_front) {
            rf.i1 = 0;
            rf.i2 = 1;
            rf.v1 = self->m_v1;
            rf.v2 = self->m_v2;
            rf.normal = self->m_normal1;
        } else {
            rf.i1 = 1;
            rf.i2 = 0;
            rf.v1 = self->m_v2;
            rf.v2 = self->m_v1;
            rf.normal = b2Vec2_neg(&self->m_normal1);
        }
    } else {
        manifold->type = b2Manifold_e_faceB;
        ie[0].v = self->m_v1;
        ie[0].id.cf.indexA = 0;
        ie[0].id.cf.indexB = (uint8)primaryAxis.index;
        ie[0].id.cf.typeA = b2ContactFeature_e_vertex;
        ie[0].id.cf.typeB = b2ContactFeature_e_face;
        ie[1].v = self->m_v2;
        ie[1].id.cf.indexA = 0;
        ie[1].id.cf.indexB = (uint8)primaryAxis.index;
        ie[1].id.cf.typeA = b2ContactFeature_e_vertex;
        ie[1].id.cf.typeB = b2ContactFeature_e_face;
        rf.i1 = primaryAxis.index;
        rf.i2 = rf.i1 + 1 < self->m_polygonB.count ? rf.i1 + 1 : 0;
        rf.v1 = self->m_polygonB.vertices[rf.i1];
        rf.v2 = self->m_polygonB.vertices[rf.i2];
        rf.normal = self->m_polygonB.normals[rf.i1];
    }
    b2Vec2_Set(&rf.sideNormal1, rf.normal.y, -rf.normal.x);
    rf.sideNormal2 = b2Vec2_neg(&rf.sideNormal1);
    rf.sideOffset1 = b2Dot(rf.sideNormal1, rf.v1);
    rf.sideOffset2 = b2Dot(rf.sideNormal2, rf.v2);
    b2ClipVertex clipPoints1[2];
    b2ClipVertex clipPoints2[2];
    int32 np;
    np = b2ClipSegmentToLine(clipPoints1, ie, rf.sideNormal1, rf.sideOffset1, rf.i1);
    if (np < 2) {
        return;
    }
    np = b2ClipSegmentToLine(clipPoints2, clipPoints1, rf.sideNormal2, rf.sideOffset2, rf.i2);
    if (np < 2) {
        return;
    }
    if (primaryAxis.type == b2EPAxis_e_edgeA) {
        manifold->localNormal = rf.normal;
        manifold->localPoint = rf.v1;
    } else {
        manifold->localNormal = polygonB->m_normals[rf.i1];
        manifold->localPoint = polygonB->m_vertices[rf.i1];
    }
    int32 pointCount = 0;
    for (int32 i = 0; i < 2; ++i) {
        float32 separation;
        separation = b2Dot(rf.normal, b2_sub(clipPoints2[i].v, rf.v1));
        if (separation <= self->m_radius) {
            b2ManifoldPoint *cp = manifold->points + pointCount;
            if (primaryAxis.type == b2EPAxis_e_edgeA) {
                cp->localPoint = b2MulT_5(self->m_xf, clipPoints2[i].v);
                cp->id = clipPoints2[i].id;
            } else {
                cp->localPoint = clipPoints2[i].v;
                cp->id.cf.typeA = clipPoints2[i].id.cf.typeB;
                cp->id.cf.typeB = clipPoints2[i].id.cf.typeA;
                cp->id.cf.indexA = clipPoints2[i].id.cf.indexB;
                cp->id.cf.indexB = clipPoints2[i].id.cf.indexA;
            }
            ++pointCount;
        }
    }
    manifold->pointCount = pointCount;
}
static b2EPAxis b2EPCollider_ComputeEdgeSeparation(b2EPCollider *self) {
    b2EPAxis axis;
    axis.type = b2EPAxis_e_edgeA;
    axis.index = self->m_front ? 0 : 1;
    axis.separation = 3.40282347E+38f;
    for (int32 i = 0; i < self->m_polygonB.count; ++i) {
        float32 s = b2Dot(self->m_normal, b2_sub(self->m_polygonB.vertices[i], self->m_v1));
        if (s < axis.separation) {
            axis.separation = s;
        }
    }
    return axis;
}
static b2EPAxis b2EPCollider_ComputePolygonSeparation(b2EPCollider *self) {
    b2EPAxis axis;
    axis.type = b2EPAxis_e_unknown;
    axis.index = -1;
    axis.separation = -3.40282347E+38f;
    b2Vec2 perp = b2Vec2_make_2(-self->m_normal.y, self->m_normal.x);
    for (int32 i = 0; i < self->m_polygonB.count; ++i) {
        b2Vec2 n = b2Vec2_neg(&self->m_polygonB.normals[i]);
        float32 s1 = b2Dot(n, b2_sub(self->m_polygonB.vertices[i], self->m_v1));
        float32 s2 = b2Dot(n, b2_sub(self->m_polygonB.vertices[i], self->m_v2));
        float32 s = b2Min(s1, s2);
        if (s > self->m_radius) {
            axis.type = b2EPAxis_e_edgeB;
            axis.index = i;
            axis.separation = s;
            return axis;
        }
        if (b2Dot(n, perp) >= 0.0f) {
            if (b2Dot(b2_sub(n, self->m_upperLimit), self->m_normal) < -(2.0f / 180.0f * 3.14159274f)) {
                continue;
            }
        } else {
            if (b2Dot(b2_sub(n, self->m_lowerLimit), self->m_normal) < -(2.0f / 180.0f * 3.14159274f)) {
                continue;
            }
        }
        if (s > axis.separation) {
            axis.type = b2EPAxis_e_edgeB;
            axis.index = i;
            axis.separation = s;
        }
    }
    return axis;
}
static float32 b2FindMaxSeparation(int32 *edgeIndex, b2PolygonShape *poly1, b2Transform xf1, b2PolygonShape *poly2, b2Transform xf2) {
    int32 count1 = poly1->m_count;
    int32 count2 = poly2->m_count;
    b2Vec2 *n1s = poly1->m_normals;
    b2Vec2 *v1s = poly1->m_vertices;
    b2Vec2 *v2s = poly2->m_vertices;
    b2Transform xf = b2MulT_6(xf2, xf1);
    int32 bestIndex = 0;
    float32 maxSeparation = -3.40282347E+38f;
    for (int32 i = 0; i < count1; ++i) {
        b2Vec2 n = b2Mul_5(xf.q, n1s[i]);
        b2Vec2 v1 = b2Mul_6(xf, v1s[i]);
        float32 si = 3.40282347E+38f;
        for (int32 j = 0; j < count2; ++j) {
            float32 sij = b2Dot(n, b2_sub(v2s[j], v1));
            if (sij < si) {
                si = sij;
            }
        }
        if (si > maxSeparation) {
            maxSeparation = si;
            bestIndex = i;
        }
    }
    (*edgeIndex) = bestIndex;
    return maxSeparation;
}
static void b2FindIncidentEdge(b2ClipVertex *c, b2PolygonShape *poly1, b2Transform xf1, int32 edge1, b2PolygonShape *poly2, b2Transform xf2) {
    b2Vec2 *normals1 = poly1->m_normals;
    int32 count2 = poly2->m_count;
    b2Vec2 *vertices2 = poly2->m_vertices;
    b2Vec2 *normals2 = poly2->m_normals;
    b2Assert((0 <= edge1 && edge1 < poly1->m_count));
    b2Vec2 normal1 = b2MulT_4(xf2.q, b2Mul_5(xf1.q, normals1[edge1]));
    int32 index = 0;
    float32 minDot = 3.40282347E+38f;
    for (int32 i = 0; i < count2; ++i) {
        float32 dot = b2Dot(normal1, normals2[i]);
        if (dot < minDot) {
            minDot = dot;
            index = i;
        }
    }
    int32 i1 = index;
    int32 i2 = i1 + 1 < count2 ? i1 + 1 : 0;
    c[0].v = b2Mul_6(xf2, vertices2[i1]);
    c[0].id.cf.indexA = (uint8)edge1;
    c[0].id.cf.indexB = (uint8)i1;
    c[0].id.cf.typeA = b2ContactFeature_e_face;
    c[0].id.cf.typeB = b2ContactFeature_e_vertex;
    c[1].v = b2Mul_6(xf2, vertices2[i2]);
    c[1].id.cf.indexA = (uint8)edge1;
    c[1].id.cf.indexB = (uint8)i2;
    c[1].id.cf.typeA = b2ContactFeature_e_face;
    c[1].id.cf.typeB = b2ContactFeature_e_vertex;
}
static b2DistanceProxy *b2DistanceProxy_ctor(b2DistanceProxy *self) {
    self->m_vertices = NULL;
    self->m_count = 0;
    self->m_radius = 0.0f;
    return self;
}
static void b2DistanceProxy_Set(b2DistanceProxy *self, b2Shape *shape, int32 index) {
    switch (b2Shape_GetType(shape)) {
        case b2Shape_e_circle:
            {
                b2CircleShape *circle = ((b2CircleShape *)shape);
                self->m_vertices = &circle->m_p;
                self->m_count = 1;
                self->m_radius = ((b2Shape *)circle)->m_radius;
            }
        break;
        case b2Shape_e_polygon:
            {
                b2PolygonShape *polygon = ((b2PolygonShape *)shape);
                self->m_vertices = polygon->m_vertices;
                self->m_count = polygon->m_count;
                self->m_radius = ((b2Shape *)polygon)->m_radius;
            }
        break;
        case b2Shape_e_chain:
            {
                b2ChainShape *chain = ((b2ChainShape *)shape);
                b2Assert((0 <= index && index < chain->m_count));
                self->m_buffer[0] = chain->m_vertices[index];
                if (index + 1 < chain->m_count) {
                    self->m_buffer[1] = chain->m_vertices[index + 1];
                } else {
                    self->m_buffer[1] = chain->m_vertices[0];
                }
                self->m_vertices = self->m_buffer;
                self->m_count = 2;
                self->m_radius = ((b2Shape *)chain)->m_radius;
            }
        break;
        case b2Shape_e_edge:
            {
                b2EdgeShape *edge = ((b2EdgeShape *)shape);
                self->m_vertices = &edge->m_vertex1;
                self->m_count = 2;
                self->m_radius = ((b2Shape *)edge)->m_radius;
            }
        break;
        default:
            b2Assert(false);
    }
}
static int32 b2DistanceProxy_GetSupport(b2DistanceProxy *self, b2Vec2 d) {
    int32 bestIndex = 0;
    float32 bestValue = b2Dot(self->m_vertices[0], d);
    for (int32 i = 1; i < self->m_count; ++i) {
        float32 value = b2Dot(self->m_vertices[i], d);
        if (value > bestValue) {
            bestIndex = i;
            bestValue = value;
        }
    }
    return bestIndex;
}
static b2Vec2 b2DistanceProxy_GetVertex(b2DistanceProxy *self, int32 index) {
    b2Assert((0 <= index && index < self->m_count));
    return self->m_vertices[index];
}
static b2DistanceInput *b2DistanceInput_ctor(b2DistanceInput *self) {
    b2DistanceProxy_ctor(&self->proxyA);
    b2DistanceProxy_ctor(&self->proxyB);
    return self;
}
static void b2Distance_2(b2DistanceOutput *output, b2SimplexCache *cache, b2DistanceInput *input) {
    ++b2_gjkCalls;
    b2DistanceProxy *proxyA = &input->proxyA;
    b2DistanceProxy *proxyB = &input->proxyB;
    b2Transform transformA = input->transformA;
    b2Transform transformB = input->transformB;
    b2Simplex simplex;
    b2Simplex_ReadCache(&simplex, cache, proxyA, transformA, proxyB, transformB);
    b2SimplexVertex *vertices = &simplex.m_v1;
    int32 k_maxIters = 20;
    int32 saveA[3];
    int32 saveB[3];
    int32 saveCount = 0;
    float32 distanceSqr1 = 3.40282347E+38f;
    float32 distanceSqr2 = distanceSqr1;
    int32 iter = 0;
    while (iter < k_maxIters) {
        saveCount = simplex.m_count;
        for (int32 i = 0; i < saveCount; ++i) {
            saveA[i] = vertices[i].indexA;
            saveB[i] = vertices[i].indexB;
        }
        switch (simplex.m_count) {
            case 1:
                break;
            case 2:
                b2Simplex_Solve2(&simplex);
            break;
            case 3:
                b2Simplex_Solve3(&simplex);
            break;
            default:
                b2Assert(false);
        }
        if (simplex.m_count == 3) {
            break;
        }
        b2Vec2 p = b2Simplex_GetClosestPoint(&simplex);
        distanceSqr2 = b2Vec2_LengthSquared(&p);
        if (distanceSqr2 >= distanceSqr1) {
        }
        distanceSqr1 = distanceSqr2;
        b2Vec2 d = b2Simplex_GetSearchDirection(&simplex);
        if (b2Vec2_LengthSquared(&d) < 1.1920929E-7f * 1.1920929E-7f) {
            break;
        }
        b2SimplexVertex *vertex = vertices + simplex.m_count;
        vertex->indexA = b2DistanceProxy_GetSupport(proxyA, b2MulT_4(transformA.q, b2Vec2_neg(&d)));
        vertex->wA = b2Mul_6(transformA, b2DistanceProxy_GetVertex(proxyA, vertex->indexA));
        b2Vec2 wBLocal;
        vertex->indexB = b2DistanceProxy_GetSupport(proxyB, b2MulT_4(transformB.q, d));
        vertex->wB = b2Mul_6(transformB, b2DistanceProxy_GetVertex(proxyB, vertex->indexB));
        vertex->w = b2_sub(vertex->wB, vertex->wA);
        ++iter;
        ++b2_gjkIters;
        bool duplicate = false;
        for (int32 i = 0; i < saveCount; ++i) {
            if (vertex->indexA == saveA[i] && vertex->indexB == saveB[i]) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            break;
        }
        ++simplex.m_count;
    }
    b2_gjkMaxIters = b2Max_3(b2_gjkMaxIters, iter);
    b2Simplex_GetWitnessPoints(&simplex, &output->pointA, &output->pointB);
    output->distance = b2Distance(output->pointA, output->pointB);
    output->iterations = iter;
    b2Simplex_WriteCache(&simplex, cache);
    if (input->useRadii) {
        float32 rA = proxyA->m_radius;
        float32 rB = proxyB->m_radius;
        if (output->distance > rA + rB && output->distance > 1.1920929E-7f) {
            output->distance -= rA + rB;
            b2Vec2 normal = b2_sub(output->pointB, output->pointA);
            b2Vec2_Normalize(&normal);
            b2Vec2_addto(&output->pointA, b2_mul(rA, normal));
            b2Vec2_subfrom(&output->pointB, b2_mul(rB, normal));
        } else {
            b2Vec2 p = b2_mul(0.5f, (b2_add(output->pointA, output->pointB)));
            output->pointA = p;
            output->pointB = p;
            output->distance = 0.0f;
        }
    }
}
static void b2Simplex_ReadCache(b2Simplex *self, b2SimplexCache *cache, b2DistanceProxy *proxyA, b2Transform transformA, b2DistanceProxy *proxyB, b2Transform transformB) {
    b2Assert((cache->count <= 3));
    self->m_count = cache->count;
    b2SimplexVertex *vertices = &self->m_v1;
    for (int32 i = 0; i < self->m_count; ++i) {
        b2SimplexVertex *v = vertices + i;
        v->indexA = cache->indexA[i];
        v->indexB = cache->indexB[i];
        b2Vec2 wALocal = b2DistanceProxy_GetVertex(proxyA, v->indexA);
        b2Vec2 wBLocal = b2DistanceProxy_GetVertex(proxyB, v->indexB);
        v->wA = b2Mul_6(transformA, wALocal);
        v->wB = b2Mul_6(transformB, wBLocal);
        v->w = b2_sub(v->wB, v->wA);
        v->a = 0.0f;
    }
    if (self->m_count > 1) {
        float32 metric1 = cache->metric;
        float32 metric2 = b2Simplex_GetMetric(self);
        if (metric2 < 0.5f * metric1 || 2.0f * metric1 < metric2 || metric2 < 1.1920929E-7f) {
            self->m_count = 0;
        }
    }
    if (self->m_count == 0) {
        b2SimplexVertex *v = vertices + 0;
        v->indexA = 0;
        v->indexB = 0;
        b2Vec2 wALocal = b2DistanceProxy_GetVertex(proxyA, 0);
        b2Vec2 wBLocal = b2DistanceProxy_GetVertex(proxyB, 0);
        v->wA = b2Mul_6(transformA, wALocal);
        v->wB = b2Mul_6(transformB, wBLocal);
        v->w = b2_sub(v->wB, v->wA);
        v->a = 1.0f;
        self->m_count = 1;
    }
}
static void b2Simplex_WriteCache(b2Simplex *self, b2SimplexCache *cache) {
    cache->metric = b2Simplex_GetMetric(self);
    cache->count = (uint16)self->m_count;
    b2SimplexVertex *vertices = &self->m_v1;
    for (int32 i = 0; i < self->m_count; ++i) {
        cache->indexA[i] = (uint8)(vertices[i].indexA);
        cache->indexB[i] = (uint8)(vertices[i].indexB);
    }
}
static b2Vec2 b2Simplex_GetSearchDirection(b2Simplex *self) {
    switch (self->m_count) {
        case 1:
            return b2Vec2_neg(&self->m_v1.w);
        case 2:
            {
                b2Vec2 e12 = b2_sub(self->m_v2.w, self->m_v1.w);
                float32 sgn = b2Cross(e12, b2Vec2_neg(&self->m_v1.w));
                if (sgn > 0.0f) {
                    return b2Cross_3(1.0f, e12);
                } else {
                    return b2Cross_2(e12, 1.0f);
                }
            }
        default:
            b2Assert(false);
        return b2Vec2_zero;
    }
}
static b2Vec2 b2Simplex_GetClosestPoint(b2Simplex *self) {
    switch (self->m_count) {
        case 0:
            b2Assert(false);
        return b2Vec2_zero;
        case 1:
            return self->m_v1.w;
        case 2:
            return b2_add(b2_mul(self->m_v1.a, self->m_v1.w), b2_mul(self->m_v2.a, self->m_v2.w));
        case 3:
            return b2Vec2_zero;
        default:
            b2Assert(false);
        return b2Vec2_zero;
    }
}
static void b2Simplex_GetWitnessPoints(b2Simplex *self, b2Vec2 *pA, b2Vec2 *pB) {
    switch (self->m_count) {
        case 0:
            b2Assert(false);
        break;
        case 1:
            (*pA) = self->m_v1.wA;
        (*pB) = self->m_v1.wB;
        break;
        case 2:
            (*pA) = b2_add(b2_mul(self->m_v1.a, self->m_v1.wA), b2_mul(self->m_v2.a, self->m_v2.wA));
        (*pB) = b2_add(b2_mul(self->m_v1.a, self->m_v1.wB), b2_mul(self->m_v2.a, self->m_v2.wB));
        break;
        case 3:
            (*pA) = b2_add(b2_add(b2_mul(self->m_v1.a, self->m_v1.wA), b2_mul(self->m_v2.a, self->m_v2.wA)), b2_mul(self->m_v3.a, self->m_v3.wA));
        (*pB) = (*pA);
        break;
        default:
            b2Assert(false);
        break;
    }
}
static float32 b2Simplex_GetMetric(b2Simplex *self) {
    switch (self->m_count) {
        case 0:
            b2Assert(false);
        return 0.0f;
        case 1:
            return 0.0f;
        case 2:
            return b2Distance(self->m_v1.w, self->m_v2.w);
        case 3:
            return b2Cross(b2_sub(self->m_v2.w, self->m_v1.w), b2_sub(self->m_v3.w, self->m_v1.w));
        default:
            b2Assert(false);
        return 0.0f;
    }
}
static void b2Simplex_Solve2(b2Simplex *self) {
    b2Vec2 w1 = self->m_v1.w;
    b2Vec2 w2 = self->m_v2.w;
    b2Vec2 e12 = b2_sub(w2, w1);
    float32 d12_2 = -b2Dot(w1, e12);
    if (d12_2 <= 0.0f) {
        self->m_v1.a = 1.0f;
        self->m_count = 1;
        return;
    }
    float32 d12_1 = b2Dot(w2, e12);
    if (d12_1 <= 0.0f) {
        self->m_v2.a = 1.0f;
        self->m_count = 1;
        self->m_v1 = self->m_v2;
        return;
    }
    float32 inv_d12 = 1.0f / (d12_1 + d12_2);
    self->m_v1.a = d12_1 * inv_d12;
    self->m_v2.a = d12_2 * inv_d12;
    self->m_count = 2;
}
static void b2Simplex_Solve3(b2Simplex *self) {
    b2Vec2 w1 = self->m_v1.w;
    b2Vec2 w2 = self->m_v2.w;
    b2Vec2 w3 = self->m_v3.w;
    b2Vec2 e12 = b2_sub(w2, w1);
    float32 w1e12 = b2Dot(w1, e12);
    float32 w2e12 = b2Dot(w2, e12);
    float32 d12_1 = w2e12;
    float32 d12_2 = -w1e12;
    b2Vec2 e13 = b2_sub(w3, w1);
    float32 w1e13 = b2Dot(w1, e13);
    float32 w3e13 = b2Dot(w3, e13);
    float32 d13_1 = w3e13;
    float32 d13_2 = -w1e13;
    b2Vec2 e23 = b2_sub(w3, w2);
    float32 w2e23 = b2Dot(w2, e23);
    float32 w3e23 = b2Dot(w3, e23);
    float32 d23_1 = w3e23;
    float32 d23_2 = -w2e23;
    float32 n123 = b2Cross(e12, e13);
    float32 d123_1 = n123 * b2Cross(w2, w3);
    float32 d123_2 = n123 * b2Cross(w3, w1);
    float32 d123_3 = n123 * b2Cross(w1, w2);
    if (d12_2 <= 0.0f && d13_2 <= 0.0f) {
        self->m_v1.a = 1.0f;
        self->m_count = 1;
        return;
    }
    if (d12_1 > 0.0f && d12_2 > 0.0f && d123_3 <= 0.0f) {
        float32 inv_d12 = 1.0f / (d12_1 + d12_2);
        self->m_v1.a = d12_1 * inv_d12;
        self->m_v2.a = d12_2 * inv_d12;
        self->m_count = 2;
        return;
    }
    if (d13_1 > 0.0f && d13_2 > 0.0f && d123_2 <= 0.0f) {
        float32 inv_d13 = 1.0f / (d13_1 + d13_2);
        self->m_v1.a = d13_1 * inv_d13;
        self->m_v3.a = d13_2 * inv_d13;
        self->m_count = 2;
        self->m_v2 = self->m_v3;
        return;
    }
    if (d12_1 <= 0.0f && d23_2 <= 0.0f) {
        self->m_v2.a = 1.0f;
        self->m_count = 1;
        self->m_v1 = self->m_v2;
        return;
    }
    if (d13_1 <= 0.0f && d23_1 <= 0.0f) {
        self->m_v3.a = 1.0f;
        self->m_count = 1;
        self->m_v1 = self->m_v3;
        return;
    }
    if (d23_1 > 0.0f && d23_2 > 0.0f && d123_1 <= 0.0f) {
        float32 inv_d23 = 1.0f / (d23_1 + d23_2);
        self->m_v2.a = d23_1 * inv_d23;
        self->m_v3.a = d23_2 * inv_d23;
        self->m_count = 2;
        self->m_v1 = self->m_v3;
        return;
    }
    float32 inv_d123 = 1.0f / (d123_1 + d123_2 + d123_3);
    self->m_v1.a = d123_1 * inv_d123;
    self->m_v2.a = d123_2 * inv_d123;
    self->m_v3.a = d123_3 * inv_d123;
    self->m_count = 3;
}
static b2TOIInput *b2TOIInput_ctor(b2TOIInput *self) {
    b2DistanceProxy_ctor(&self->proxyA);
    b2DistanceProxy_ctor(&self->proxyB);
    return self;
}
static void b2TimeOfImpact(b2TOIOutput *output, b2TOIInput *input) {
    b2Timer timer;
    ++b2_toiCalls;
    output->state = b2TOIOutput_e_unknown;
    output->t = input->tMax;
    b2DistanceProxy *proxyA = &input->proxyA;
    b2DistanceProxy *proxyB = &input->proxyB;
    b2Sweep sweepA = input->sweepA;
    b2Sweep sweepB = input->sweepB;
    b2Sweep_Normalize(&sweepA);
    b2Sweep_Normalize(&sweepB);
    float32 tMax = input->tMax;
    float32 totalRadius = proxyA->m_radius + proxyB->m_radius;
    float32 target = b2Max(0.00499999989f, totalRadius - 3.0f * 0.00499999989f);
    float32 tolerance = 0.25f * 0.00499999989f;
    b2Assert((target > tolerance));
    float32 t1 = 0.0f;
    int32 k_maxIterations = 20;
    int32 iter = 0;
    b2SimplexCache cache;
    cache.count = 0;
    b2DistanceInput distanceInput;
    b2DistanceInput_ctor(&distanceInput);
    distanceInput.proxyA = input->proxyA;
    distanceInput.proxyB = input->proxyB;
    distanceInput.useRadii = false;
    for (; ; ) {
        b2Transform xfA;
        b2Transform xfB;
        b2Sweep_GetTransform(&sweepA, &xfA, t1);
        b2Sweep_GetTransform(&sweepB, &xfB, t1);
        distanceInput.transformA = xfA;
        distanceInput.transformB = xfB;
        b2DistanceOutput distanceOutput;
        b2Distance_2(&distanceOutput, &cache, &distanceInput);
        if (distanceOutput.distance <= 0.0f) {
            output->state = b2TOIOutput_e_overlapped;
            output->t = 0.0f;
            break;
        }
        if (distanceOutput.distance < target + tolerance) {
            output->state = b2TOIOutput_e_touching;
            output->t = t1;
            break;
        }
        b2SeparationFunction fcn;
        b2SeparationFunction_Initialize(&fcn, &cache, proxyA, sweepA, proxyB, sweepB, t1);
        bool done = false;
        float32 t2 = tMax;
        int32 pushBackIter = 0;
        for (; ; ) {
            int32 indexA;
            int32 indexB;
            float32 s2 = b2SeparationFunction_FindMinSeparation(&fcn, &indexA, &indexB, t2);
            if (s2 > target + tolerance) {
                output->state = b2TOIOutput_e_separated;
                output->t = tMax;
                done = true;
                break;
            }
            if (s2 > target - tolerance) {
                t1 = t2;
                break;
            }
            float32 s1 = b2SeparationFunction_Evaluate(&fcn, indexA, indexB, t1);
            if (s1 < target - tolerance) {
                output->state = b2TOIOutput_e_failed;
                output->t = t1;
                done = true;
                break;
            }
            if (s1 <= target + tolerance) {
                output->state = b2TOIOutput_e_touching;
                output->t = t1;
                done = true;
                break;
            }
            int32 rootIterCount = 0;
            float32 a1 = t1;
            float32 a2 = t2;
            for (; ; ) {
                float32 t;
                if (rootIterCount & 1) {
                    t = a1 + (target - s1) * (a2 - a1) / (s2 - s1);
                } else {
                    t = 0.5f * (a1 + a2);
                }
                ++rootIterCount;
                ++b2_toiRootIters;
                float32 s = b2SeparationFunction_Evaluate(&fcn, indexA, indexB, t);
                if (b2Abs(s - target) < tolerance) {
                    t2 = t;
                    break;
                }
                if (s > target) {
                    a1 = t;
                    s1 = s;
                } else {
                    a2 = t;
                    s2 = s;
                }
                if (rootIterCount == 50) {
                    break;
                }
            }
            b2_toiMaxRootIters = b2Max_3(b2_toiMaxRootIters, rootIterCount);
            ++pushBackIter;
            if (pushBackIter == 8) {
                break;
            }
        }
        ++iter;
        ++b2_toiIters;
        if (done) {
            break;
        }
        if (iter == k_maxIterations) {
            output->state = b2TOIOutput_e_failed;
            output->t = t1;
            break;
        }
    }
    b2_toiMaxIters = b2Max_3(b2_toiMaxIters, iter);
    float32 time = b2Timer_GetMilliseconds(&timer);
    b2_toiMaxTime = b2Max(b2_toiMaxTime, time);
    b2_toiTime += time;
}
static float32 b2SeparationFunction_Initialize(b2SeparationFunction *self, b2SimplexCache *cache, b2DistanceProxy *proxyA, b2Sweep sweepA, b2DistanceProxy *proxyB, b2Sweep sweepB, float32 t1) {
    self->m_proxyA = proxyA;
    self->m_proxyB = proxyB;
    int32 count = cache->count;
    b2Assert((0 < count && count < 3));
    self->m_sweepA = sweepA;
    self->m_sweepB = sweepB;
    b2Transform xfA;
    b2Transform xfB;
    b2Sweep_GetTransform(&self->m_sweepA, &xfA, t1);
    b2Sweep_GetTransform(&self->m_sweepB, &xfB, t1);
    if (count == 1) {
        self->m_type = b2SeparationFunction_e_points;
        b2Vec2 localPointA = b2DistanceProxy_GetVertex(self->m_proxyA, cache->indexA[0]);
        b2Vec2 localPointB = b2DistanceProxy_GetVertex(self->m_proxyB, cache->indexB[0]);
        b2Vec2 pointA = b2Mul_6(xfA, localPointA);
        b2Vec2 pointB = b2Mul_6(xfB, localPointB);
        self->m_axis = b2_sub(pointB, pointA);
        float32 s = b2Vec2_Normalize(&self->m_axis);
        return s;
    } else if (cache->indexA[0] == cache->indexA[1]) {
        self->m_type = b2SeparationFunction_e_faceB;
        b2Vec2 localPointB1 = b2DistanceProxy_GetVertex(proxyB, cache->indexB[0]);
        b2Vec2 localPointB2 = b2DistanceProxy_GetVertex(proxyB, cache->indexB[1]);
        self->m_axis = b2Cross_2(b2_sub(localPointB2, localPointB1), 1.0f);
        b2Vec2_Normalize(&self->m_axis);
        b2Vec2 normal = b2Mul_5(xfB.q, self->m_axis);
        self->m_localPoint = b2_mul(0.5f, (b2_add(localPointB1, localPointB2)));
        b2Vec2 pointB = b2Mul_6(xfB, self->m_localPoint);
        b2Vec2 localPointA = b2DistanceProxy_GetVertex(proxyA, cache->indexA[0]);
        b2Vec2 pointA = b2Mul_6(xfA, localPointA);
        float32 s = b2Dot(b2_sub(pointA, pointB), normal);
        if (s < 0.0f) {
            self->m_axis = b2Vec2_neg(&self->m_axis);
            s = -s;
        }
        return s;
    } else {
        self->m_type = b2SeparationFunction_e_faceA;
        b2Vec2 localPointA1 = b2DistanceProxy_GetVertex(self->m_proxyA, cache->indexA[0]);
        b2Vec2 localPointA2 = b2DistanceProxy_GetVertex(self->m_proxyA, cache->indexA[1]);
        self->m_axis = b2Cross_2(b2_sub(localPointA2, localPointA1), 1.0f);
        b2Vec2_Normalize(&self->m_axis);
        b2Vec2 normal = b2Mul_5(xfA.q, self->m_axis);
        self->m_localPoint = b2_mul(0.5f, (b2_add(localPointA1, localPointA2)));
        b2Vec2 pointA = b2Mul_6(xfA, self->m_localPoint);
        b2Vec2 localPointB = b2DistanceProxy_GetVertex(self->m_proxyB, cache->indexB[0]);
        b2Vec2 pointB = b2Mul_6(xfB, localPointB);
        float32 s = b2Dot(b2_sub(pointB, pointA), normal);
        if (s < 0.0f) {
            self->m_axis = b2Vec2_neg(&self->m_axis);
            s = -s;
        }
        return s;
    }
}
static float32 b2SeparationFunction_FindMinSeparation(b2SeparationFunction *self, int32 *indexA, int32 *indexB, float32 t) {
    b2Transform xfA;
    b2Transform xfB;
    b2Sweep_GetTransform(&self->m_sweepA, &xfA, t);
    b2Sweep_GetTransform(&self->m_sweepB, &xfB, t);
    switch (self->m_type) {
        case b2SeparationFunction_e_points:
            {
                b2Vec2 axisA = b2MulT_4(xfA.q, self->m_axis);
                b2Vec2 axisB = b2MulT_4(xfB.q, b2Vec2_neg(&self->m_axis));
                (*indexA) = b2DistanceProxy_GetSupport(self->m_proxyA, axisA);
                (*indexB) = b2DistanceProxy_GetSupport(self->m_proxyB, axisB);
                b2Vec2 localPointA = b2DistanceProxy_GetVertex(self->m_proxyA, (*indexA));
                b2Vec2 localPointB = b2DistanceProxy_GetVertex(self->m_proxyB, (*indexB));
                b2Vec2 pointA = b2Mul_6(xfA, localPointA);
                b2Vec2 pointB = b2Mul_6(xfB, localPointB);
                float32 separation = b2Dot(b2_sub(pointB, pointA), self->m_axis);
                return separation;
            }
        case b2SeparationFunction_e_faceA:
            {
                b2Vec2 normal = b2Mul_5(xfA.q, self->m_axis);
                b2Vec2 pointA = b2Mul_6(xfA, self->m_localPoint);
                b2Vec2 axisB = b2MulT_4(xfB.q, b2Vec2_neg(&normal));
                (*indexA) = -1;
                (*indexB) = b2DistanceProxy_GetSupport(self->m_proxyB, axisB);
                b2Vec2 localPointB = b2DistanceProxy_GetVertex(self->m_proxyB, (*indexB));
                b2Vec2 pointB = b2Mul_6(xfB, localPointB);
                float32 separation = b2Dot(b2_sub(pointB, pointA), normal);
                return separation;
            }
        case b2SeparationFunction_e_faceB:
            {
                b2Vec2 normal = b2Mul_5(xfB.q, self->m_axis);
                b2Vec2 pointB = b2Mul_6(xfB, self->m_localPoint);
                b2Vec2 axisA = b2MulT_4(xfA.q, b2Vec2_neg(&normal));
                (*indexB) = -1;
                (*indexA) = b2DistanceProxy_GetSupport(self->m_proxyA, axisA);
                b2Vec2 localPointA = b2DistanceProxy_GetVertex(self->m_proxyA, (*indexA));
                b2Vec2 pointA = b2Mul_6(xfA, localPointA);
                float32 separation = b2Dot(b2_sub(pointA, pointB), normal);
                return separation;
            }
        default:
            b2Assert(false);
        (*indexA) = -1;
        (*indexB) = -1;
        return 0.0f;
    }
}
static float32 b2SeparationFunction_Evaluate(b2SeparationFunction *self, int32 indexA, int32 indexB, float32 t) {
    b2Transform xfA;
    b2Transform xfB;
    b2Sweep_GetTransform(&self->m_sweepA, &xfA, t);
    b2Sweep_GetTransform(&self->m_sweepB, &xfB, t);
    switch (self->m_type) {
        case b2SeparationFunction_e_points:
            {
                b2Vec2 localPointA = b2DistanceProxy_GetVertex(self->m_proxyA, indexA);
                b2Vec2 localPointB = b2DistanceProxy_GetVertex(self->m_proxyB, indexB);
                b2Vec2 pointA = b2Mul_6(xfA, localPointA);
                b2Vec2 pointB = b2Mul_6(xfB, localPointB);
                float32 separation = b2Dot(b2_sub(pointB, pointA), self->m_axis);
                return separation;
            }
        case b2SeparationFunction_e_faceA:
            {
                b2Vec2 normal = b2Mul_5(xfA.q, self->m_axis);
                b2Vec2 pointA = b2Mul_6(xfA, self->m_localPoint);
                b2Vec2 localPointB = b2DistanceProxy_GetVertex(self->m_proxyB, indexB);
                b2Vec2 pointB = b2Mul_6(xfB, localPointB);
                float32 separation = b2Dot(b2_sub(pointB, pointA), normal);
                return separation;
            }
        case b2SeparationFunction_e_faceB:
            {
                b2Vec2 normal = b2Mul_5(xfB.q, self->m_axis);
                b2Vec2 pointB = b2Mul_6(xfB, self->m_localPoint);
                b2Vec2 localPointA = b2DistanceProxy_GetVertex(self->m_proxyA, indexA);
                b2Vec2 pointA = b2Mul_6(xfA, localPointA);
                float32 separation = b2Dot(b2_sub(pointA, pointB), normal);
                return separation;
            }
        default:
            b2Assert(false);
        return 0.0f;
    }
}
static b2StackAllocator *b2StackAllocator_ctor(b2StackAllocator *self) {
    self->m_index = 0;
    self->m_allocation = 0;
    self->m_maxAllocation = 0;
    self->m_entryCount = 0;
    return self;
}
static void b2StackAllocator_dtor(b2StackAllocator *self) {
    b2Assert((self->m_index == 0));
    b2Assert((self->m_entryCount == 0));
}
static void *b2StackAllocator_Allocate(b2StackAllocator *self, int32 size) {
    b2Assert((self->m_entryCount < b2_maxStackEntries));
    b2StackEntry *entry = self->m_entries + self->m_entryCount;
    entry->size = size;
    if (self->m_index + size > b2_stackSize) {
        entry->data = (char *)(b2Alloc(size));
        entry->usedMalloc = true;
    } else {
        entry->data = self->m_data + self->m_index;
        entry->usedMalloc = false;
        self->m_index += size;
    }
    self->m_allocation += size;
    self->m_maxAllocation = b2Max_3(self->m_maxAllocation, self->m_allocation);
    ++self->m_entryCount;
    return entry->data;
}
static void b2StackAllocator_Free(b2StackAllocator *self, void *p) {
    b2Assert((self->m_entryCount > 0));
    b2StackEntry *entry = self->m_entries + self->m_entryCount - 1;
    b2Assert((p == entry->data));
    if (entry->usedMalloc) {
        b2Free(p);
    } else {
        self->m_index -= entry->size;
    }
    self->m_allocation -= entry->size;
    --self->m_entryCount;
    p = NULL;
}
static b2BodyDef *b2BodyDef_ctor(b2BodyDef *self) {
    self->userData = NULL;
    b2Vec2_Set(&self->position, 0.0f, 0.0f);
    self->angle = 0.0f;
    b2Vec2_Set(&self->linearVelocity, 0.0f, 0.0f);
    self->angularVelocity = 0.0f;
    self->linearDamping = 0.0f;
    self->angularDamping = 0.0f;
    self->allowSleep = true;
    self->awake = true;
    self->fixedRotation = false;
    self->bullet = false;
    self->type = b2_staticBody;
    self->active = true;
    self->gravityScale = 1.0f;
    return self;
}
static b2Fixture *b2Body_CreateFixture(b2Body *self, b2FixtureDef *def) {
    b2Assert((b2World_IsLocked(self->m_world) == false));
    if (b2World_IsLocked(self->m_world) == true) {
        return NULL;
    }
    b2BlockAllocator *allocator = &self->m_world->m_blockAllocator;
    void *memory = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2Fixture));
    b2Fixture *fixture = b2Fixture_ctor((b2Fixture *)memory);
    b2Fixture_Create(fixture, allocator, self, def);
    if (self->m_flags & b2Body_e_activeFlag) {
        b2BroadPhase *broadPhase = &self->m_world->m_contactManager.m_broadPhase;
        b2Fixture_CreateProxies(fixture, broadPhase, self->m_xf);
    }
    fixture->m_next = self->m_fixtureList;
    self->m_fixtureList = fixture;
    ++self->m_fixtureCount;
    fixture->m_body = self;
    if (fixture->m_density > 0.0f) {
        b2Body_ResetMassData(self);
    }
    self->m_world->m_flags |= b2World_e_newFixture;
    return fixture;
}
static void b2Body_DestroyFixture(b2Body *self, b2Fixture *fixture) {
    b2Assert((b2World_IsLocked(self->m_world) == false));
    if (b2World_IsLocked(self->m_world) == true) {
        return;
    }
    b2Assert((fixture->m_body == self));
    b2Assert((self->m_fixtureCount > 0));
    b2Fixture **node = &self->m_fixtureList;
    bool found = false;
    while ((*node) != NULL) {
        if ((*node) == fixture) {
            (*node) = fixture->m_next;
            found = true;
            break;
        }
        node = &((*node))->m_next;
    }
    b2Assert(found);
    b2ContactEdge *edge = self->m_contactList;
    while (edge) {
        b2Contact *c = edge->contact;
        edge = edge->next;
        b2Fixture *fixtureA = b2Contact_GetFixtureA(c);
        b2Fixture *fixtureB = b2Contact_GetFixtureB(c);
        if (fixture == fixtureA || fixture == fixtureB) {
            b2ContactManager_Destroy(&self->m_world->m_contactManager, c);
        }
    }
    b2BlockAllocator *allocator = &self->m_world->m_blockAllocator;
    if (self->m_flags & b2Body_e_activeFlag) {
        b2BroadPhase *broadPhase = &self->m_world->m_contactManager.m_broadPhase;
        b2Fixture_DestroyProxies(fixture, broadPhase);
    }
    b2Fixture_Destroy(fixture, allocator);
    fixture->m_body = NULL;
    fixture->m_next = NULL;
    b2Fixture_dtor(fixture);
    b2BlockAllocator_Free(allocator, fixture, (int32)sizeof(b2Fixture));
    --self->m_fixtureCount;
    b2Body_ResetMassData(self);
}
static void b2Body_SetTransform(b2Body *self, b2Vec2 position, float32 angle) {
    b2Assert((b2World_IsLocked(self->m_world) == false));
    if (b2World_IsLocked(self->m_world) == true) {
        return;
    }
    b2Rot_Set(&self->m_xf.q, angle);
    self->m_xf.p = position;
    self->m_sweep.c = b2Mul_6(self->m_xf, self->m_sweep.localCenter);
    self->m_sweep.a = angle;
    self->m_sweep.c0 = self->m_sweep.c;
    self->m_sweep.a0 = angle;
    b2BroadPhase *broadPhase = &self->m_world->m_contactManager.m_broadPhase;
    for (b2Fixture *f = self->m_fixtureList; f; f = f->m_next) {
        b2Fixture_Synchronize(f, broadPhase, self->m_xf, self->m_xf);
    }
}
static b2Transform b2Body_GetTransform(b2Body *self) {
    return self->m_xf;
}
static b2Vec2 b2Body_GetPosition(b2Body *self) {
    return self->m_xf.p;
}
static float32 b2Body_GetAngle(b2Body *self) {
    return self->m_sweep.a;
}
static b2Vec2 b2Body_GetWorldCenter(b2Body *self) {
    return self->m_sweep.c;
}
static b2Vec2 b2Body_GetLocalCenter(b2Body *self) {
    return self->m_sweep.localCenter;
}
static void b2Body_SetLinearVelocity(b2Body *self, b2Vec2 v) {
    if (self->m_type == b2_staticBody) {
        return;
    }
    if (b2Dot(v, v) > 0.0f) {
        b2Body_SetAwake(self, true);
    }
    self->m_linearVelocity = v;
}
static b2Vec2 b2Body_GetLinearVelocity(b2Body *self) {
    return self->m_linearVelocity;
}
static void b2Body_SetAngularVelocity(b2Body *self, float32 w) {
    if (self->m_type == b2_staticBody) {
        return;
    }
    if (w * w > 0.0f) {
        b2Body_SetAwake(self, true);
    }
    self->m_angularVelocity = w;
}
static float32 b2Body_GetAngularVelocity(b2Body *self) {
    return self->m_angularVelocity;
}
static void b2Body_ApplyForce(b2Body *self, b2Vec2 force, b2Vec2 point, bool wake) {
    if (self->m_type != b2_dynamicBody) {
        return;
    }
    if (wake && (self->m_flags & b2Body_e_awakeFlag) == 0) {
        b2Body_SetAwake(self, true);
    }
    if (self->m_flags & b2Body_e_awakeFlag) {
        b2Vec2_addto(&self->m_force, force);
        self->m_torque += b2Cross(b2_sub(point, self->m_sweep.c), force);
    }
}
static void b2Body_ApplyForceToCenter(b2Body *self, b2Vec2 force, bool wake) {
    if (self->m_type != b2_dynamicBody) {
        return;
    }
    if (wake && (self->m_flags & b2Body_e_awakeFlag) == 0) {
        b2Body_SetAwake(self, true);
    }
    if (self->m_flags & b2Body_e_awakeFlag) {
        b2Vec2_addto(&self->m_force, force);
    }
}
static void b2Body_ApplyTorque(b2Body *self, float32 torque, bool wake) {
    if (self->m_type != b2_dynamicBody) {
        return;
    }
    if (wake && (self->m_flags & b2Body_e_awakeFlag) == 0) {
        b2Body_SetAwake(self, true);
    }
    if (self->m_flags & b2Body_e_awakeFlag) {
        self->m_torque += torque;
    }
}
static void b2Body_ApplyLinearImpulse(b2Body *self, b2Vec2 impulse, b2Vec2 point, bool wake) {
    if (self->m_type != b2_dynamicBody) {
        return;
    }
    if (wake && (self->m_flags & b2Body_e_awakeFlag) == 0) {
        b2Body_SetAwake(self, true);
    }
    if (self->m_flags & b2Body_e_awakeFlag) {
        b2Vec2_addto(&self->m_linearVelocity, b2_mul(self->m_invMass, impulse));
        self->m_angularVelocity += self->m_invI * b2Cross(b2_sub(point, self->m_sweep.c), impulse);
    }
}
static void b2Body_ApplyAngularImpulse(b2Body *self, float32 impulse, bool wake) {
    if (self->m_type != b2_dynamicBody) {
        return;
    }
    if (wake && (self->m_flags & b2Body_e_awakeFlag) == 0) {
        b2Body_SetAwake(self, true);
    }
    if (self->m_flags & b2Body_e_awakeFlag) {
        self->m_angularVelocity += self->m_invI * impulse;
    }
}
static float32 b2Body_GetMass(b2Body *self) {
    return self->m_mass;
}
static float32 b2Body_GetInertia(b2Body *self) {
    return self->m_I + self->m_mass * b2Dot(self->m_sweep.localCenter, self->m_sweep.localCenter);
}
static void b2Body_GetMassData(b2Body *self, b2MassData *data) {
    data->mass = self->m_mass;
    data->I = self->m_I + self->m_mass * b2Dot(self->m_sweep.localCenter, self->m_sweep.localCenter);
    data->center = self->m_sweep.localCenter;
}
static void b2Body_SetMassData(b2Body *self, b2MassData *massData) {
    b2Assert((b2World_IsLocked(self->m_world) == false));
    if (b2World_IsLocked(self->m_world) == true) {
        return;
    }
    if (self->m_type != b2_dynamicBody) {
        return;
    }
    self->m_invMass = 0.0f;
    self->m_I = 0.0f;
    self->m_invI = 0.0f;
    self->m_mass = massData->mass;
    if (self->m_mass <= 0.0f) {
        self->m_mass = 1.0f;
    }
    self->m_invMass = 1.0f / self->m_mass;
    if (massData->I > 0.0f && (self->m_flags & b2Body_e_fixedRotationFlag) == 0) {
        self->m_I = massData->I - self->m_mass * b2Dot(massData->center, massData->center);
        b2Assert((self->m_I > 0.0f));
        self->m_invI = 1.0f / self->m_I;
    }
    b2Vec2 oldCenter = self->m_sweep.c;
    self->m_sweep.localCenter = massData->center;
    self->m_sweep.c0 = self->m_sweep.c = b2Mul_6(self->m_xf, self->m_sweep.localCenter);
    b2Vec2_addto(&self->m_linearVelocity, b2Cross_3(self->m_angularVelocity, b2_sub(self->m_sweep.c, oldCenter)));
}
static void b2Body_ResetMassData(b2Body *self) {
    self->m_mass = 0.0f;
    self->m_invMass = 0.0f;
    self->m_I = 0.0f;
    self->m_invI = 0.0f;
    b2Vec2_SetZero(&self->m_sweep.localCenter);
    if (self->m_type == b2_staticBody || self->m_type == b2_kinematicBody) {
        self->m_sweep.c0 = self->m_xf.p;
        self->m_sweep.c = self->m_xf.p;
        self->m_sweep.a0 = self->m_sweep.a;
        return;
    }
    b2Assert((self->m_type == b2_dynamicBody));
    b2Vec2 localCenter = b2Vec2_zero;
    for (b2Fixture *f = self->m_fixtureList; f; f = f->m_next) {
        if (f->m_density == 0.0f) {
            continue;
        }
        b2MassData massData;
        b2Fixture_GetMassData(f, &massData);
        self->m_mass += massData.mass;
        b2Vec2_addto(&localCenter, b2_mul(massData.mass, massData.center));
        self->m_I += massData.I;
    }
    if (self->m_mass > 0.0f) {
        self->m_invMass = 1.0f / self->m_mass;
        b2Vec2_mulby(&localCenter, self->m_invMass);
    } else {
        self->m_mass = 1.0f;
        self->m_invMass = 1.0f;
    }
    if (self->m_I > 0.0f && (self->m_flags & b2Body_e_fixedRotationFlag) == 0) {
        self->m_I -= self->m_mass * b2Dot(localCenter, localCenter);
        b2Assert((self->m_I > 0.0f));
        self->m_invI = 1.0f / self->m_I;
    } else {
        self->m_I = 0.0f;
        self->m_invI = 0.0f;
    }
    b2Vec2 oldCenter = self->m_sweep.c;
    self->m_sweep.localCenter = localCenter;
    self->m_sweep.c0 = self->m_sweep.c = b2Mul_6(self->m_xf, self->m_sweep.localCenter);
    b2Vec2_addto(&self->m_linearVelocity, b2Cross_3(self->m_angularVelocity, b2_sub(self->m_sweep.c, oldCenter)));
}
static b2Vec2 b2Body_GetWorldPoint(b2Body *self, b2Vec2 localPoint) {
    return b2Mul_6(self->m_xf, localPoint);
}
static b2Vec2 b2Body_GetWorldVector(b2Body *self, b2Vec2 localVector) {
    return b2Mul_5(self->m_xf.q, localVector);
}
static b2Vec2 b2Body_GetLocalPoint(b2Body *self, b2Vec2 worldPoint) {
    return b2MulT_5(self->m_xf, worldPoint);
}
static b2Vec2 b2Body_GetLocalVector(b2Body *self, b2Vec2 worldVector) {
    return b2MulT_4(self->m_xf.q, worldVector);
}
static b2Vec2 b2Body_GetLinearVelocityFromWorldPoint(b2Body *self, b2Vec2 worldPoint) {
    return b2_add(self->m_linearVelocity, b2Cross_3(self->m_angularVelocity, b2_sub(worldPoint, self->m_sweep.c)));
}
static b2Vec2 b2Body_GetLinearVelocityFromLocalPoint(b2Body *self, b2Vec2 localPoint) {
    return b2Body_GetLinearVelocityFromWorldPoint(self, b2Body_GetWorldPoint(self, localPoint));
}
static float32 b2Body_GetLinearDamping(b2Body *self) {
    return self->m_linearDamping;
}
static void b2Body_SetLinearDamping(b2Body *self, float32 linearDamping) {
    self->m_linearDamping = linearDamping;
}
static float32 b2Body_GetAngularDamping(b2Body *self) {
    return self->m_angularDamping;
}
static void b2Body_SetAngularDamping(b2Body *self, float32 angularDamping) {
    self->m_angularDamping = angularDamping;
}
static float32 b2Body_GetGravityScale(b2Body *self) {
    return self->m_gravityScale;
}
static void b2Body_SetGravityScale(b2Body *self, float32 scale) {
    self->m_gravityScale = scale;
}
static void b2Body_SetType(b2Body *self, int32 type) {
    b2Assert((b2World_IsLocked(self->m_world) == false));
    if (b2World_IsLocked(self->m_world) == true) {
        return;
    }
    if (self->m_type == type) {
        return;
    }
    self->m_type = type;
    b2Body_ResetMassData(self);
    if (self->m_type == b2_staticBody) {
        b2Vec2_SetZero(&self->m_linearVelocity);
        self->m_angularVelocity = 0.0f;
        self->m_sweep.a0 = self->m_sweep.a;
        self->m_sweep.c0 = self->m_sweep.c;
        b2Body_SynchronizeFixtures(self);
    }
    b2Body_SetAwake(self, true);
    b2Vec2_SetZero(&self->m_force);
    self->m_torque = 0.0f;
    b2ContactEdge *ce = self->m_contactList;
    while (ce) {
        b2ContactEdge *ce0 = ce;
        ce = ce->next;
        b2ContactManager_Destroy(&self->m_world->m_contactManager, ce0->contact);
    }
    self->m_contactList = NULL;
    b2BroadPhase *broadPhase = &self->m_world->m_contactManager.m_broadPhase;
    for (b2Fixture *f = self->m_fixtureList; f; f = f->m_next) {
        int32 proxyCount = f->m_proxyCount;
        for (int32 i = 0; i < proxyCount; ++i) {
            b2BroadPhase_TouchProxy(broadPhase, f->m_proxies[i].proxyId);
        }
    }
}
static int32 b2Body_GetType(b2Body *self) {
    return self->m_type;
}
static void b2Body_SetBullet(b2Body *self, bool flag) {
    if (flag) {
        self->m_flags |= b2Body_e_bulletFlag;
    } else {
        self->m_flags &= ~b2Body_e_bulletFlag;
    }
}
static bool b2Body_IsBullet(b2Body *self) {
    return (self->m_flags & b2Body_e_bulletFlag) == b2Body_e_bulletFlag;
}
static void b2Body_SetSleepingAllowed(b2Body *self, bool flag) {
    if (flag) {
        self->m_flags |= b2Body_e_autoSleepFlag;
    } else {
        self->m_flags &= ~b2Body_e_autoSleepFlag;
        b2Body_SetAwake(self, true);
    }
}
static bool b2Body_IsSleepingAllowed(b2Body *self) {
    return (self->m_flags & b2Body_e_autoSleepFlag) == b2Body_e_autoSleepFlag;
}
static void b2Body_SetAwake(b2Body *self, bool flag) {
    if (flag) {
        if ((self->m_flags & b2Body_e_awakeFlag) == 0) {
            self->m_flags |= b2Body_e_awakeFlag;
            self->m_sleepTime = 0.0f;
        }
    } else {
        self->m_flags &= ~b2Body_e_awakeFlag;
        self->m_sleepTime = 0.0f;
        b2Vec2_SetZero(&self->m_linearVelocity);
        self->m_angularVelocity = 0.0f;
        b2Vec2_SetZero(&self->m_force);
        self->m_torque = 0.0f;
    }
}
static bool b2Body_IsAwake(b2Body *self) {
    return (self->m_flags & b2Body_e_awakeFlag) == b2Body_e_awakeFlag;
}
static void b2Body_SetActive(b2Body *self, bool flag) {
    b2Assert((b2World_IsLocked(self->m_world) == false));
    if (flag == b2Body_IsActive(self)) {
        return;
    }
    if (flag) {
        self->m_flags |= b2Body_e_activeFlag;
        b2BroadPhase *broadPhase = &self->m_world->m_contactManager.m_broadPhase;
        for (b2Fixture *f = self->m_fixtureList; f; f = f->m_next) {
            b2Fixture_CreateProxies(f, broadPhase, self->m_xf);
        }
    } else {
        self->m_flags &= ~b2Body_e_activeFlag;
        b2BroadPhase *broadPhase = &self->m_world->m_contactManager.m_broadPhase;
        for (b2Fixture *f = self->m_fixtureList; f; f = f->m_next) {
            b2Fixture_DestroyProxies(f, broadPhase);
        }
        b2ContactEdge *ce = self->m_contactList;
        while (ce) {
            b2ContactEdge *ce0 = ce;
            ce = ce->next;
            b2ContactManager_Destroy(&self->m_world->m_contactManager, ce0->contact);
        }
        self->m_contactList = NULL;
    }
}
static bool b2Body_IsActive(b2Body *self) {
    return (self->m_flags & b2Body_e_activeFlag) == b2Body_e_activeFlag;
}
static void b2Body_SetFixedRotation(b2Body *self, bool flag) {
    bool status = (self->m_flags & b2Body_e_fixedRotationFlag) == b2Body_e_fixedRotationFlag;
    if (status == flag) {
        return;
    }
    if (flag) {
        self->m_flags |= b2Body_e_fixedRotationFlag;
    } else {
        self->m_flags &= ~b2Body_e_fixedRotationFlag;
    }
    self->m_angularVelocity = 0.0f;
    b2Body_ResetMassData(self);
}
static bool b2Body_IsFixedRotation(b2Body *self) {
    return (self->m_flags & b2Body_e_fixedRotationFlag) == b2Body_e_fixedRotationFlag;
}
static b2Fixture *b2Body_GetFixtureList(b2Body *self) {
    return self->m_fixtureList;
}
static b2JointEdge *b2Body_GetJointList(b2Body *self) {
    return self->m_jointList;
}
static b2ContactEdge *b2Body_GetContactList(b2Body *self) {
    return self->m_contactList;
}
static b2Body *b2Body_GetNext(b2Body *self) {
    return self->m_next;
}
static void *b2Body_GetUserData(b2Body *self) {
    return self->m_userData;
}
static b2World *b2Body_GetWorld(b2Body *self) {
    return self->m_world;
}
static b2Body *b2Body_ctor(b2Body *self, b2BodyDef *bd, b2World *world) {
    b2Assert((b2Vec2_IsValid(&bd->position)));
    b2Assert((b2Vec2_IsValid(&bd->linearVelocity)));
    b2Assert((b2IsValid(bd->angle)));
    b2Assert((b2IsValid(bd->angularVelocity)));
    b2Assert((b2IsValid(bd->angularDamping) && bd->angularDamping >= 0.0f));
    b2Assert((b2IsValid(bd->linearDamping) && bd->linearDamping >= 0.0f));
    self->m_flags = 0;
    if (bd->bullet) {
        self->m_flags |= b2Body_e_bulletFlag;
    }
    if (bd->fixedRotation) {
        self->m_flags |= b2Body_e_fixedRotationFlag;
    }
    if (bd->allowSleep) {
        self->m_flags |= b2Body_e_autoSleepFlag;
    }
    if (bd->awake) {
        self->m_flags |= b2Body_e_awakeFlag;
    }
    if (bd->active) {
        self->m_flags |= b2Body_e_activeFlag;
    }
    self->m_world = world;
    self->m_xf.p = bd->position;
    b2Rot_Set(&self->m_xf.q, bd->angle);
    b2Vec2_SetZero(&self->m_sweep.localCenter);
    self->m_sweep.c0 = self->m_xf.p;
    self->m_sweep.c = self->m_xf.p;
    self->m_sweep.a0 = bd->angle;
    self->m_sweep.a = bd->angle;
    self->m_sweep.alpha0 = 0.0f;
    self->m_jointList = NULL;
    self->m_contactList = NULL;
    self->m_prev = NULL;
    self->m_next = NULL;
    self->m_linearVelocity = bd->linearVelocity;
    self->m_angularVelocity = bd->angularVelocity;
    self->m_linearDamping = bd->linearDamping;
    self->m_angularDamping = bd->angularDamping;
    self->m_gravityScale = bd->gravityScale;
    b2Vec2_SetZero(&self->m_force);
    self->m_torque = 0.0f;
    self->m_sleepTime = 0.0f;
    self->m_type = bd->type;
    if (self->m_type == b2_dynamicBody) {
        self->m_mass = 1.0f;
        self->m_invMass = 1.0f;
    } else {
        self->m_mass = 0.0f;
        self->m_invMass = 0.0f;
    }
    self->m_I = 0.0f;
    self->m_invI = 0.0f;
    self->m_userData = bd->userData;
    self->m_fixtureList = NULL;
    self->m_fixtureCount = 0;
    return self;
}
static void b2Body_dtor(b2Body *self) {
}
static void b2Body_SynchronizeFixtures(b2Body *self) {
    b2Transform xf1;
    b2Rot_Set(&xf1.q, self->m_sweep.a0);
    xf1.p = b2_sub(self->m_sweep.c0, b2Mul_5(xf1.q, self->m_sweep.localCenter));
    b2BroadPhase *broadPhase = &self->m_world->m_contactManager.m_broadPhase;
    for (b2Fixture *f = self->m_fixtureList; f; f = f->m_next) {
        b2Fixture_Synchronize(f, broadPhase, xf1, self->m_xf);
    }
}
static void b2Body_SynchronizeTransform(b2Body *self) {
    b2Rot_Set(&self->m_xf.q, self->m_sweep.a);
    self->m_xf.p = b2_sub(self->m_sweep.c, b2Mul_5(self->m_xf.q, self->m_sweep.localCenter));
}
static bool b2Body_ShouldCollide(b2Body *self, b2Body *other) {
    if (self->m_type != b2_dynamicBody && other->m_type != b2_dynamicBody) {
        return false;
    }
    for (b2JointEdge *jn = self->m_jointList; jn; jn = jn->next) {
        if (jn->other == other) {
            if (jn->joint->m_collideConnected == false) {
                return false;
            }
        }
    }
    return true;
}
static void b2Body_Advance(b2Body *self, float32 alpha) {
    b2Sweep_Advance(&self->m_sweep, alpha);
    self->m_sweep.c = self->m_sweep.c0;
    self->m_sweep.a = self->m_sweep.a0;
    b2Rot_Set(&self->m_xf.q, self->m_sweep.a);
    self->m_xf.p = b2_sub(self->m_sweep.c, b2Mul_5(self->m_xf.q, self->m_sweep.localCenter));
}
static b2Filter *b2Filter_ctor(b2Filter *self) {
    self->categoryBits = 1;
    self->maskBits = 65535;
    self->groupIndex = 0;
    return self;
}
static b2FixtureDef *b2FixtureDef_ctor(b2FixtureDef *self) {
    b2Filter_ctor(&self->filter);
    self->shape = NULL;
    self->userData = NULL;
    self->friction = 0.200000003f;
    self->restitution = 0.0f;
    self->density = 0.0f;
    self->isSensor = false;
    return self;
}
static int32 b2Fixture_GetType(b2Fixture *self) {
    return b2Shape_GetType(self->m_shape);
}
static b2Shape *b2Fixture_GetShape(b2Fixture *self) {
    return self->m_shape;
}
static void b2Fixture_SetSensor(b2Fixture *self, bool sensor) {
    if (sensor != self->m_isSensor) {
        b2Body_SetAwake(self->m_body, true);
        self->m_isSensor = sensor;
    }
}
static bool b2Fixture_IsSensor(b2Fixture *self) {
    return self->m_isSensor;
}
static void b2Fixture_SetFilterData(b2Fixture *self, b2Filter filter) {
    self->m_filter = filter;
    b2Fixture_Refilter(self);
}
static b2Filter b2Fixture_GetFilterData(b2Fixture *self) {
    return self->m_filter;
}
static void b2Fixture_Refilter(b2Fixture *self) {
    if (self->m_body == NULL) {
        return;
    }
    b2ContactEdge *edge = b2Body_GetContactList(self->m_body);
    while (edge) {
        b2Contact *contact = edge->contact;
        b2Fixture *fixtureA = b2Contact_GetFixtureA(contact);
        b2Fixture *fixtureB = b2Contact_GetFixtureB(contact);
        if (fixtureA == self || fixtureB == self) {
            b2Contact_FlagForFiltering(contact);
        }
        edge = edge->next;
    }
    b2World *world = b2Body_GetWorld(self->m_body);
    if (world == NULL) {
        return;
    }
    b2BroadPhase *broadPhase = &world->m_contactManager.m_broadPhase;
    for (int32 i = 0; i < self->m_proxyCount; ++i) {
        b2BroadPhase_TouchProxy(broadPhase, self->m_proxies[i].proxyId);
    }
}
static b2Body *b2Fixture_GetBody(b2Fixture *self) {
    return self->m_body;
}
static b2Fixture *b2Fixture_GetNext(b2Fixture *self) {
    return self->m_next;
}
static void *b2Fixture_GetUserData(b2Fixture *self) {
    return self->m_userData;
}
static bool b2Fixture_TestPoint(b2Fixture *self, b2Vec2 p) {
    return self->m_shape->vt->TestPoint(self->m_shape, b2Body_GetTransform(self->m_body), p);
}
static bool b2Fixture_RayCast(b2Fixture *self, b2RayCastOutput *output, b2RayCastInput input, int32 childIndex) {
    return self->m_shape->vt->RayCast(self->m_shape, output, input, b2Body_GetTransform(self->m_body), childIndex);
}
static void b2Fixture_GetMassData(b2Fixture *self, b2MassData *massData) {
    self->m_shape->vt->ComputeMass(self->m_shape, massData, self->m_density);
}
static void b2Fixture_SetDensity(b2Fixture *self, float32 density) {
    b2Assert((b2IsValid(density) && density >= 0.0f));
    self->m_density = density;
}
static float32 b2Fixture_GetDensity(b2Fixture *self) {
    return self->m_density;
}
static float32 b2Fixture_GetFriction(b2Fixture *self) {
    return self->m_friction;
}
static void b2Fixture_SetFriction(b2Fixture *self, float32 friction) {
    self->m_friction = friction;
}
static float32 b2Fixture_GetRestitution(b2Fixture *self) {
    return self->m_restitution;
}
static void b2Fixture_SetRestitution(b2Fixture *self, float32 restitution) {
    self->m_restitution = restitution;
}
static b2AABB b2Fixture_GetAABB(b2Fixture *self, int32 childIndex) {
    b2Assert((0 <= childIndex && childIndex < self->m_proxyCount));
    return self->m_proxies[childIndex].aabb;
}
static b2Fixture *b2Fixture_ctor(b2Fixture *self) {
    b2Filter_ctor(&self->m_filter);
    self->m_userData = NULL;
    self->m_body = NULL;
    self->m_next = NULL;
    self->m_proxies = NULL;
    self->m_proxyCount = 0;
    self->m_shape = NULL;
    self->m_density = 0.0f;
    return self;
}
static void b2Fixture_Create(b2Fixture *self, b2BlockAllocator *allocator, b2Body *body, b2FixtureDef *def) {
    self->m_userData = def->userData;
    self->m_friction = def->friction;
    self->m_restitution = def->restitution;
    self->m_body = body;
    self->m_next = NULL;
    self->m_filter = def->filter;
    self->m_isSensor = def->isSensor;
    self->m_shape = def->shape->vt->Clone(def->shape, allocator);
    int32 childCount = self->m_shape->vt->GetChildCount(self->m_shape);
    self->m_proxies = (b2FixtureProxy *)(b2BlockAllocator_Allocate(allocator, childCount * (int32)sizeof(b2FixtureProxy)));
    for (int32 i = 0; i < childCount; ++i) {
        self->m_proxies[i].fixture = NULL;
        self->m_proxies[i].proxyId = b2BroadPhase_e_nullProxy;
    }
    self->m_proxyCount = 0;
    self->m_density = def->density;
}
static void b2Fixture_Destroy(b2Fixture *self, b2BlockAllocator *allocator) {
    b2Assert((self->m_proxyCount == 0));
    int32 childCount = self->m_shape->vt->GetChildCount(self->m_shape);
    b2BlockAllocator_Free(allocator, self->m_proxies, childCount * (int32)sizeof(b2FixtureProxy));
    self->m_proxies = NULL;
    switch (self->m_shape->m_type) {
        case b2Shape_e_circle:
            {
                b2CircleShape *s = ((b2CircleShape *)(self->m_shape));
                ((b2Shape *)s)->vt->dtor((b2Shape *)s);
                b2BlockAllocator_Free(allocator, s, (int32)sizeof(b2CircleShape));
            }
        break;
        case b2Shape_e_edge:
            {
                b2EdgeShape *s = ((b2EdgeShape *)(self->m_shape));
                ((b2Shape *)s)->vt->dtor((b2Shape *)s);
                b2BlockAllocator_Free(allocator, s, (int32)sizeof(b2EdgeShape));
            }
        break;
        case b2Shape_e_polygon:
            {
                b2PolygonShape *s = ((b2PolygonShape *)(self->m_shape));
                ((b2Shape *)s)->vt->dtor((b2Shape *)s);
                b2BlockAllocator_Free(allocator, s, (int32)sizeof(b2PolygonShape));
            }
        break;
        case b2Shape_e_chain:
            {
                b2ChainShape *s = ((b2ChainShape *)(self->m_shape));
                ((b2Shape *)s)->vt->dtor((b2Shape *)s);
                b2BlockAllocator_Free(allocator, s, (int32)sizeof(b2ChainShape));
            }
        break;
        default:
            b2Assert(false);
        break;
    }
    self->m_shape = NULL;
}
static void b2Fixture_CreateProxies(b2Fixture *self, b2BroadPhase *broadPhase, b2Transform xf) {
    b2Assert((self->m_proxyCount == 0));
    self->m_proxyCount = self->m_shape->vt->GetChildCount(self->m_shape);
    for (int32 i = 0; i < self->m_proxyCount; ++i) {
        b2FixtureProxy *proxy = self->m_proxies + i;
        self->m_shape->vt->ComputeAABB(self->m_shape, &proxy->aabb, xf, i);
        proxy->proxyId = b2BroadPhase_CreateProxy(broadPhase, proxy->aabb, proxy);
        proxy->fixture = self;
        proxy->childIndex = i;
    }
}
static void b2Fixture_DestroyProxies(b2Fixture *self, b2BroadPhase *broadPhase) {
    for (int32 i = 0; i < self->m_proxyCount; ++i) {
        b2FixtureProxy *proxy = self->m_proxies + i;
        b2BroadPhase_DestroyProxy(broadPhase, proxy->proxyId);
        proxy->proxyId = b2BroadPhase_e_nullProxy;
    }
    self->m_proxyCount = 0;
}
static void b2Fixture_Synchronize(b2Fixture *self, b2BroadPhase *broadPhase, b2Transform transform1, b2Transform transform2) {
    if (self->m_proxyCount == 0) {
        return;
    }
    for (int32 i = 0; i < self->m_proxyCount; ++i) {
        b2FixtureProxy *proxy = self->m_proxies + i;
        b2AABB aabb1;
        b2AABB aabb2;
        self->m_shape->vt->ComputeAABB(self->m_shape, &aabb1, transform1, proxy->childIndex);
        self->m_shape->vt->ComputeAABB(self->m_shape, &aabb2, transform2, proxy->childIndex);
        b2AABB_Combine_2(&proxy->aabb, aabb1, aabb2);
        b2Vec2 displacement = b2_sub(transform2.p, transform1.p);
        b2BroadPhase_MoveProxy(broadPhase, proxy->proxyId, proxy->aabb, displacement);
    }
}
static void b2Fixture_dtor(b2Fixture *self) {
}
static float32 b2MixFriction(float32 friction1, float32 friction2) {
    return sqrtf(friction1 * friction2);
}
static float32 b2MixRestitution(float32 restitution1, float32 restitution2) {
    return restitution1 > restitution2 ? restitution1 : restitution2;
}
static b2Manifold *b2Contact_GetManifold(b2Contact *self) {
    return &self->m_manifold;
}
static void b2Contact_GetWorldManifold(b2Contact *self, b2WorldManifold *worldManifold) {
    b2Body *bodyA = b2Fixture_GetBody(self->m_fixtureA);
    b2Body *bodyB = b2Fixture_GetBody(self->m_fixtureB);
    b2Shape *shapeA = b2Fixture_GetShape(self->m_fixtureA);
    b2Shape *shapeB = b2Fixture_GetShape(self->m_fixtureB);
    b2WorldManifold_Initialize(worldManifold, &self->m_manifold, b2Body_GetTransform(bodyA), shapeA->m_radius, b2Body_GetTransform(bodyB), shapeB->m_radius);
}
static bool b2Contact_IsTouching(b2Contact *self) {
    return (self->m_flags & b2Contact_e_touchingFlag) == b2Contact_e_touchingFlag;
}
static void b2Contact_SetEnabled(b2Contact *self, bool flag) {
    if (flag) {
        self->m_flags |= b2Contact_e_enabledFlag;
    } else {
        self->m_flags &= ~b2Contact_e_enabledFlag;
    }
}
static bool b2Contact_IsEnabled(b2Contact *self) {
    return (self->m_flags & b2Contact_e_enabledFlag) == b2Contact_e_enabledFlag;
}
static b2Contact *b2Contact_GetNext(b2Contact *self) {
    return self->m_next;
}
static b2Fixture *b2Contact_GetFixtureA(b2Contact *self) {
    return self->m_fixtureA;
}
static int32 b2Contact_GetChildIndexA(b2Contact *self) {
    return self->m_indexA;
}
static b2Fixture *b2Contact_GetFixtureB(b2Contact *self) {
    return self->m_fixtureB;
}
static int32 b2Contact_GetChildIndexB(b2Contact *self) {
    return self->m_indexB;
}
static void b2Contact_SetFriction(b2Contact *self, float32 friction) {
    self->m_friction = friction;
}
static float32 b2Contact_GetFriction(b2Contact *self) {
    return self->m_friction;
}
static void b2Contact_ResetFriction(b2Contact *self) {
    self->m_friction = b2MixFriction(self->m_fixtureA->m_friction, self->m_fixtureB->m_friction);
}
static void b2Contact_SetRestitution(b2Contact *self, float32 restitution) {
    self->m_restitution = restitution;
}
static float32 b2Contact_GetRestitution(b2Contact *self) {
    return self->m_restitution;
}
static void b2Contact_ResetRestitution(b2Contact *self) {
    self->m_restitution = b2MixRestitution(self->m_fixtureA->m_restitution, self->m_fixtureB->m_restitution);
}
static void b2Contact_SetTangentSpeed(b2Contact *self, float32 speed) {
    self->m_tangentSpeed = speed;
}
static float32 b2Contact_GetTangentSpeed(b2Contact *self) {
    return self->m_tangentSpeed;
}
static void b2Contact_FlagForFiltering(b2Contact *self) {
    self->m_flags |= b2Contact_e_filterFlag;
}
static void b2Contact_AddType(b2ContactCreateFcn *createFcn, b2ContactDestroyFcn *destoryFcn, int32 type1, int32 type2) {
    b2Assert((0 <= type1 && type1 < b2Shape_e_typeCount));
    b2Assert((0 <= type2 && type2 < b2Shape_e_typeCount));
    b2Contact_s_registers[type1][type2].createFcn = createFcn;
    b2Contact_s_registers[type1][type2].destroyFcn = destoryFcn;
    b2Contact_s_registers[type1][type2].primary = true;
    if (type1 != type2) {
        b2Contact_s_registers[type2][type1].createFcn = createFcn;
        b2Contact_s_registers[type2][type1].destroyFcn = destoryFcn;
        b2Contact_s_registers[type2][type1].primary = false;
    }
}
static void b2Contact_InitializeRegisters(void) {
    b2Contact_AddType(b2CircleContact_Create, b2CircleContact_Destroy, b2Shape_e_circle, b2Shape_e_circle);
    b2Contact_AddType(b2PolygonAndCircleContact_Create, b2PolygonAndCircleContact_Destroy, b2Shape_e_polygon, b2Shape_e_circle);
    b2Contact_AddType(b2PolygonContact_Create, b2PolygonContact_Destroy, b2Shape_e_polygon, b2Shape_e_polygon);
    b2Contact_AddType(b2EdgeAndCircleContact_Create, b2EdgeAndCircleContact_Destroy, b2Shape_e_edge, b2Shape_e_circle);
    b2Contact_AddType(b2EdgeAndPolygonContact_Create, b2EdgeAndPolygonContact_Destroy, b2Shape_e_edge, b2Shape_e_polygon);
    b2Contact_AddType(b2ChainAndCircleContact_Create, b2ChainAndCircleContact_Destroy, b2Shape_e_chain, b2Shape_e_circle);
    b2Contact_AddType(b2ChainAndPolygonContact_Create, b2ChainAndPolygonContact_Destroy, b2Shape_e_chain, b2Shape_e_polygon);
}
static b2Contact *b2Contact_Create(b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB, b2BlockAllocator *allocator) {
    if (b2Contact_s_initialized == false) {
        b2Contact_InitializeRegisters();
        b2Contact_s_initialized = true;
    }
    int32 type1 = b2Fixture_GetType(fixtureA);
    int32 type2 = b2Fixture_GetType(fixtureB);
    b2Assert((0 <= type1 && type1 < b2Shape_e_typeCount));
    b2Assert((0 <= type2 && type2 < b2Shape_e_typeCount));
    b2ContactCreateFcn *createFcn = b2Contact_s_registers[type1][type2].createFcn;
    if (createFcn) {
        if (b2Contact_s_registers[type1][type2].primary) {
            return createFcn(fixtureA, indexA, fixtureB, indexB, allocator);
        } else {
            return createFcn(fixtureB, indexB, fixtureA, indexA, allocator);
        }
    } else {
        return NULL;
    }
}
static void b2Contact_Destroy_2(b2Contact *contact, b2BlockAllocator *allocator) {
    b2Assert((b2Contact_s_initialized == true));
    b2Fixture *fixtureA = contact->m_fixtureA;
    b2Fixture *fixtureB = contact->m_fixtureB;
    if (contact->m_manifold.pointCount > 0 && b2Fixture_IsSensor(fixtureA) == false && b2Fixture_IsSensor(fixtureB) == false) {
        b2Body_SetAwake(b2Fixture_GetBody(fixtureA), true);
        b2Body_SetAwake(b2Fixture_GetBody(fixtureB), true);
    }
    int32 typeA = b2Fixture_GetType(fixtureA);
    int32 typeB = b2Fixture_GetType(fixtureB);
    b2Assert((0 <= typeA && typeB < b2Shape_e_typeCount));
    b2Assert((0 <= typeA && typeB < b2Shape_e_typeCount));
    b2ContactDestroyFcn *destroyFcn = b2Contact_s_registers[typeA][typeB].destroyFcn;
    destroyFcn(contact, allocator);
}
static b2Contact *b2Contact_ctor_2(b2Contact *self, b2Fixture *fA, int32 indexA, b2Fixture *fB, int32 indexB) {
    self->vt = &b2Contact_vt;
    self->m_flags = b2Contact_e_enabledFlag;
    self->m_fixtureA = fA;
    self->m_fixtureB = fB;
    self->m_indexA = indexA;
    self->m_indexB = indexB;
    self->m_manifold.pointCount = 0;
    self->m_prev = NULL;
    self->m_next = NULL;
    self->m_nodeA.contact = NULL;
    self->m_nodeA.prev = NULL;
    self->m_nodeA.next = NULL;
    self->m_nodeA.other = NULL;
    self->m_nodeB.contact = NULL;
    self->m_nodeB.prev = NULL;
    self->m_nodeB.next = NULL;
    self->m_nodeB.other = NULL;
    self->m_toiCount = 0;
    self->m_friction = b2MixFriction(self->m_fixtureA->m_friction, self->m_fixtureB->m_friction);
    self->m_restitution = b2MixRestitution(self->m_fixtureA->m_restitution, self->m_fixtureB->m_restitution);
    self->m_tangentSpeed = 0.0f;
    return self;
}
static void b2Contact_dtor(b2Contact *self) {
}
static void b2Contact_Update(b2Contact *self, b2ContactListener *listener) {
    b2Manifold oldManifold = self->m_manifold;
    self->m_flags |= b2Contact_e_enabledFlag;
    bool touching = false;
    bool wasTouching = (self->m_flags & b2Contact_e_touchingFlag) == b2Contact_e_touchingFlag;
    bool sensorA = b2Fixture_IsSensor(self->m_fixtureA);
    bool sensorB = b2Fixture_IsSensor(self->m_fixtureB);
    bool sensor = sensorA || sensorB;
    b2Body *bodyA = b2Fixture_GetBody(self->m_fixtureA);
    b2Body *bodyB = b2Fixture_GetBody(self->m_fixtureB);
    b2Transform xfA = b2Body_GetTransform(bodyA);
    b2Transform xfB = b2Body_GetTransform(bodyB);
    if (sensor) {
        b2Shape *shapeA = b2Fixture_GetShape(self->m_fixtureA);
        b2Shape *shapeB = b2Fixture_GetShape(self->m_fixtureB);
        touching = b2TestOverlap(shapeA, self->m_indexA, shapeB, self->m_indexB, xfA, xfB);
        self->m_manifold.pointCount = 0;
    } else {
        self->vt->Evaluate(self, &self->m_manifold, xfA, xfB);
        touching = self->m_manifold.pointCount > 0;
        for (int32 i = 0; i < self->m_manifold.pointCount; ++i) {
            b2ManifoldPoint *mp2 = self->m_manifold.points + i;
            mp2->normalImpulse = 0.0f;
            mp2->tangentImpulse = 0.0f;
            b2ContactID id2 = mp2->id;
            for (int32 j = 0; j < oldManifold.pointCount; ++j) {
                b2ManifoldPoint *mp1 = oldManifold.points + j;
                if (mp1->id.key == id2.key) {
                    mp2->normalImpulse = mp1->normalImpulse;
                    mp2->tangentImpulse = mp1->tangentImpulse;
                    break;
                }
            }
        }
        if (touching != wasTouching) {
            b2Body_SetAwake(bodyA, true);
            b2Body_SetAwake(bodyB, true);
        }
    }
    if (touching) {
        self->m_flags |= b2Contact_e_touchingFlag;
    } else {
        self->m_flags &= ~b2Contact_e_touchingFlag;
    }
    if (wasTouching == false && touching == true && listener) {
        listener->vt->BeginContact(listener, self);
    }
    if (wasTouching == true && touching == false && listener) {
        listener->vt->EndContact(listener, self);
    }
    if (sensor == false && touching && listener) {
        listener->vt->PreSolve(listener, self, &oldManifold);
    }
}
static b2Contact *b2ChainAndCircleContact_Create(b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB, b2BlockAllocator *allocator) {
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2ChainAndCircleContact));
    return ((b2Contact *)(b2ChainAndCircleContact_ctor((b2ChainAndCircleContact *)mem, fixtureA, indexA, fixtureB, indexB)));
}
static void b2ChainAndCircleContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator) {
    ((b2Contact *)((((b2ChainAndCircleContact *)contact))))->vt->dtor((b2Contact *)((((b2ChainAndCircleContact *)contact))));
    b2BlockAllocator_Free(allocator, contact, (int32)sizeof(b2ChainAndCircleContact));
}
static b2ChainAndCircleContact *b2ChainAndCircleContact_ctor(b2ChainAndCircleContact *self, b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB) {
    b2Contact_ctor_2((b2Contact *)self, fixtureA, indexA, fixtureB, indexB);
    ((b2Contact *)self)->vt = &b2ChainAndCircleContact_vt;
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureA) == b2Shape_e_chain));
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureB) == b2Shape_e_circle));
    return self;
}
static void b2ChainAndCircleContact_dtor(b2Contact *self0) {
    b2ChainAndCircleContact *self = (b2ChainAndCircleContact *)self0;
}
static void b2ChainAndCircleContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB) {
    b2ChainAndCircleContact *self = (b2ChainAndCircleContact *)self0;
    b2ChainShape *chain = ((b2ChainShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureA)));
    b2EdgeShape edge;
    b2EdgeShape_ctor(&edge);
    b2ChainShape_GetChildEdge(chain, &edge, ((b2Contact *)self)->m_indexA);
    b2CollideEdgeAndCircle(manifold, &edge, xfA, ((b2CircleShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureB))), xfB);
}
static b2Contact *b2ChainAndPolygonContact_Create(b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB, b2BlockAllocator *allocator) {
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2ChainAndPolygonContact));
    return ((b2Contact *)(b2ChainAndPolygonContact_ctor((b2ChainAndPolygonContact *)mem, fixtureA, indexA, fixtureB, indexB)));
}
static void b2ChainAndPolygonContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator) {
    ((b2Contact *)((((b2ChainAndPolygonContact *)contact))))->vt->dtor((b2Contact *)((((b2ChainAndPolygonContact *)contact))));
    b2BlockAllocator_Free(allocator, contact, (int32)sizeof(b2ChainAndPolygonContact));
}
static b2ChainAndPolygonContact *b2ChainAndPolygonContact_ctor(b2ChainAndPolygonContact *self, b2Fixture *fixtureA, int32 indexA, b2Fixture *fixtureB, int32 indexB) {
    b2Contact_ctor_2((b2Contact *)self, fixtureA, indexA, fixtureB, indexB);
    ((b2Contact *)self)->vt = &b2ChainAndPolygonContact_vt;
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureA) == b2Shape_e_chain));
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureB) == b2Shape_e_polygon));
    return self;
}
static void b2ChainAndPolygonContact_dtor(b2Contact *self0) {
    b2ChainAndPolygonContact *self = (b2ChainAndPolygonContact *)self0;
}
static void b2ChainAndPolygonContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB) {
    b2ChainAndPolygonContact *self = (b2ChainAndPolygonContact *)self0;
    b2ChainShape *chain = ((b2ChainShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureA)));
    b2EdgeShape edge;
    b2EdgeShape_ctor(&edge);
    b2ChainShape_GetChildEdge(chain, &edge, ((b2Contact *)self)->m_indexA);
    b2CollideEdgeAndPolygon(manifold, &edge, xfA, ((b2PolygonShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureB))), xfB);
}
static b2Contact *b2CircleContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator) {
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2CircleContact));
    return ((b2Contact *)(b2CircleContact_ctor((b2CircleContact *)mem, fixtureA, fixtureB)));
}
static void b2CircleContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator) {
    ((b2Contact *)((((b2CircleContact *)contact))))->vt->dtor((b2Contact *)((((b2CircleContact *)contact))));
    b2BlockAllocator_Free(allocator, contact, (int32)sizeof(b2CircleContact));
}
static b2CircleContact *b2CircleContact_ctor(b2CircleContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB) {
    b2Contact_ctor_2((b2Contact *)self, fixtureA, 0, fixtureB, 0);
    ((b2Contact *)self)->vt = &b2CircleContact_vt;
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureA) == b2Shape_e_circle));
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureB) == b2Shape_e_circle));
    return self;
}
static void b2CircleContact_dtor(b2Contact *self0) {
    b2CircleContact *self = (b2CircleContact *)self0;
}
static void b2CircleContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB) {
    b2CircleContact *self = (b2CircleContact *)self0;
    b2CollideCircles(manifold, ((b2CircleShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureA))), xfA, ((b2CircleShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureB))), xfB);
}
static void b2ContactListener_dtor(b2ContactListener *self) {
}
static void b2ContactListener_BeginContact(b2ContactListener *self, b2Contact *contact) {
    ((void)contact);
}
static void b2ContactListener_EndContact(b2ContactListener *self, b2Contact *contact) {
    ((void)contact);
}
static void b2ContactListener_PreSolve(b2ContactListener *self, b2Contact *contact, b2Manifold *oldManifold) {
    ((void)contact);
    ((void)oldManifold);
}
static void b2ContactListener_PostSolve(b2ContactListener *self, b2Contact *contact, b2ContactImpulse *impulse) {
    ((void)contact);
    ((void)impulse);
}
static b2Contact *b2PolygonAndCircleContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator) {
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2PolygonAndCircleContact));
    return ((b2Contact *)(b2PolygonAndCircleContact_ctor((b2PolygonAndCircleContact *)mem, fixtureA, fixtureB)));
}
static void b2PolygonAndCircleContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator) {
    ((b2Contact *)((((b2PolygonAndCircleContact *)contact))))->vt->dtor((b2Contact *)((((b2PolygonAndCircleContact *)contact))));
    b2BlockAllocator_Free(allocator, contact, (int32)sizeof(b2PolygonAndCircleContact));
}
static b2PolygonAndCircleContact *b2PolygonAndCircleContact_ctor(b2PolygonAndCircleContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB) {
    b2Contact_ctor_2((b2Contact *)self, fixtureA, 0, fixtureB, 0);
    ((b2Contact *)self)->vt = &b2PolygonAndCircleContact_vt;
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureA) == b2Shape_e_polygon));
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureB) == b2Shape_e_circle));
    return self;
}
static void b2PolygonAndCircleContact_dtor(b2Contact *self0) {
    b2PolygonAndCircleContact *self = (b2PolygonAndCircleContact *)self0;
}
static void b2PolygonAndCircleContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB) {
    b2PolygonAndCircleContact *self = (b2PolygonAndCircleContact *)self0;
    b2CollidePolygonAndCircle(manifold, ((b2PolygonShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureA))), xfA, ((b2CircleShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureB))), xfB);
}
static b2Contact *b2PolygonContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator) {
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2PolygonContact));
    return ((b2Contact *)(b2PolygonContact_ctor((b2PolygonContact *)mem, fixtureA, fixtureB)));
}
static void b2PolygonContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator) {
    ((b2Contact *)((((b2PolygonContact *)contact))))->vt->dtor((b2Contact *)((((b2PolygonContact *)contact))));
    b2BlockAllocator_Free(allocator, contact, (int32)sizeof(b2PolygonContact));
}
static b2PolygonContact *b2PolygonContact_ctor(b2PolygonContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB) {
    b2Contact_ctor_2((b2Contact *)self, fixtureA, 0, fixtureB, 0);
    ((b2Contact *)self)->vt = &b2PolygonContact_vt;
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureA) == b2Shape_e_polygon));
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureB) == b2Shape_e_polygon));
    return self;
}
static void b2PolygonContact_dtor(b2Contact *self0) {
    b2PolygonContact *self = (b2PolygonContact *)self0;
}
static void b2PolygonContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB) {
    b2PolygonContact *self = (b2PolygonContact *)self0;
    b2CollidePolygons(manifold, ((b2PolygonShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureA))), xfA, ((b2PolygonShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureB))), xfB);
}
static b2Contact *b2EdgeAndCircleContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator) {
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2EdgeAndCircleContact));
    return ((b2Contact *)(b2EdgeAndCircleContact_ctor((b2EdgeAndCircleContact *)mem, fixtureA, fixtureB)));
}
static void b2EdgeAndCircleContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator) {
    ((b2Contact *)((((b2EdgeAndCircleContact *)contact))))->vt->dtor((b2Contact *)((((b2EdgeAndCircleContact *)contact))));
    b2BlockAllocator_Free(allocator, contact, (int32)sizeof(b2EdgeAndCircleContact));
}
static b2EdgeAndCircleContact *b2EdgeAndCircleContact_ctor(b2EdgeAndCircleContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB) {
    b2Contact_ctor_2((b2Contact *)self, fixtureA, 0, fixtureB, 0);
    ((b2Contact *)self)->vt = &b2EdgeAndCircleContact_vt;
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureA) == b2Shape_e_edge));
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureB) == b2Shape_e_circle));
    return self;
}
static void b2EdgeAndCircleContact_dtor(b2Contact *self0) {
    b2EdgeAndCircleContact *self = (b2EdgeAndCircleContact *)self0;
}
static void b2EdgeAndCircleContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB) {
    b2EdgeAndCircleContact *self = (b2EdgeAndCircleContact *)self0;
    b2CollideEdgeAndCircle(manifold, ((b2EdgeShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureA))), xfA, ((b2CircleShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureB))), xfB);
}
static b2Contact *b2EdgeAndPolygonContact_Create(b2Fixture *fixtureA, int32 p1, b2Fixture *fixtureB, int32 p3, b2BlockAllocator *allocator) {
    void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2EdgeAndPolygonContact));
    return ((b2Contact *)(b2EdgeAndPolygonContact_ctor((b2EdgeAndPolygonContact *)mem, fixtureA, fixtureB)));
}
static void b2EdgeAndPolygonContact_Destroy(b2Contact *contact, b2BlockAllocator *allocator) {
    ((b2Contact *)((((b2EdgeAndPolygonContact *)contact))))->vt->dtor((b2Contact *)((((b2EdgeAndPolygonContact *)contact))));
    b2BlockAllocator_Free(allocator, contact, (int32)sizeof(b2EdgeAndPolygonContact));
}
static b2EdgeAndPolygonContact *b2EdgeAndPolygonContact_ctor(b2EdgeAndPolygonContact *self, b2Fixture *fixtureA, b2Fixture *fixtureB) {
    b2Contact_ctor_2((b2Contact *)self, fixtureA, 0, fixtureB, 0);
    ((b2Contact *)self)->vt = &b2EdgeAndPolygonContact_vt;
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureA) == b2Shape_e_edge));
    b2Assert((b2Fixture_GetType(((b2Contact *)self)->m_fixtureB) == b2Shape_e_polygon));
    return self;
}
static void b2EdgeAndPolygonContact_dtor(b2Contact *self0) {
    b2EdgeAndPolygonContact *self = (b2EdgeAndPolygonContact *)self0;
}
static void b2EdgeAndPolygonContact_Evaluate(b2Contact *self0, b2Manifold *manifold, b2Transform xfA, b2Transform xfB) {
    b2EdgeAndPolygonContact *self = (b2EdgeAndPolygonContact *)self0;
    b2CollideEdgeAndPolygon(manifold, ((b2EdgeShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureA))), xfA, ((b2PolygonShape *)(b2Fixture_GetShape(((b2Contact *)self)->m_fixtureB))), xfB);
}
static b2ContactSolver *b2ContactSolver_ctor(b2ContactSolver *self, b2ContactSolverDef *def) {
    self->m_step = def->step;
    self->m_allocator = def->allocator;
    self->m_count = def->count;
    self->m_positionConstraints = (b2ContactPositionConstraint *)(b2StackAllocator_Allocate(self->m_allocator, self->m_count * (int32)sizeof(b2ContactPositionConstraint)));
    self->m_velocityConstraints = (b2ContactVelocityConstraint *)(b2StackAllocator_Allocate(self->m_allocator, self->m_count * (int32)sizeof(b2ContactVelocityConstraint)));
    self->m_positions = def->positions;
    self->m_velocities = def->velocities;
    self->m_contacts = def->contacts;
    for (int32 i = 0; i < self->m_count; ++i) {
        b2Contact *contact = self->m_contacts[i];
        b2Fixture *fixtureA = contact->m_fixtureA;
        b2Fixture *fixtureB = contact->m_fixtureB;
        b2Shape *shapeA = b2Fixture_GetShape(fixtureA);
        b2Shape *shapeB = b2Fixture_GetShape(fixtureB);
        float32 radiusA = shapeA->m_radius;
        float32 radiusB = shapeB->m_radius;
        b2Body *bodyA = b2Fixture_GetBody(fixtureA);
        b2Body *bodyB = b2Fixture_GetBody(fixtureB);
        b2Manifold *manifold = b2Contact_GetManifold(contact);
        int32 pointCount = manifold->pointCount;
        b2Assert((pointCount > 0));
        b2ContactVelocityConstraint *vc = self->m_velocityConstraints + i;
        vc->friction = contact->m_friction;
        vc->restitution = contact->m_restitution;
        vc->tangentSpeed = contact->m_tangentSpeed;
        vc->indexA = bodyA->m_islandIndex;
        vc->indexB = bodyB->m_islandIndex;
        vc->invMassA = bodyA->m_invMass;
        vc->invMassB = bodyB->m_invMass;
        vc->invIA = bodyA->m_invI;
        vc->invIB = bodyB->m_invI;
        vc->contactIndex = i;
        vc->pointCount = pointCount;
        b2Mat22_SetZero(&vc->K);
        b2Mat22_SetZero(&vc->normalMass);
        b2ContactPositionConstraint *pc = self->m_positionConstraints + i;
        pc->indexA = bodyA->m_islandIndex;
        pc->indexB = bodyB->m_islandIndex;
        pc->invMassA = bodyA->m_invMass;
        pc->invMassB = bodyB->m_invMass;
        pc->localCenterA = bodyA->m_sweep.localCenter;
        pc->localCenterB = bodyB->m_sweep.localCenter;
        pc->invIA = bodyA->m_invI;
        pc->invIB = bodyB->m_invI;
        pc->localNormal = manifold->localNormal;
        pc->localPoint = manifold->localPoint;
        pc->pointCount = pointCount;
        pc->radiusA = radiusA;
        pc->radiusB = radiusB;
        pc->type = manifold->type;
        for (int32 j = 0; j < pointCount; ++j) {
            b2ManifoldPoint *cp = manifold->points + j;
            b2VelocityConstraintPoint *vcp = vc->points + j;
            if (self->m_step.warmStarting) {
                vcp->normalImpulse = self->m_step.dtRatio * cp->normalImpulse;
                vcp->tangentImpulse = self->m_step.dtRatio * cp->tangentImpulse;
            } else {
                vcp->normalImpulse = 0.0f;
                vcp->tangentImpulse = 0.0f;
            }
            b2Vec2_SetZero(&vcp->rA);
            b2Vec2_SetZero(&vcp->rB);
            vcp->normalMass = 0.0f;
            vcp->tangentMass = 0.0f;
            vcp->velocityBias = 0.0f;
            pc->localPoints[j] = cp->localPoint;
        }
    }
    return self;
}
static void b2ContactSolver_dtor(b2ContactSolver *self) {
    b2StackAllocator_Free(self->m_allocator, self->m_velocityConstraints);
    b2StackAllocator_Free(self->m_allocator, self->m_positionConstraints);
}
static void b2ContactSolver_InitializeVelocityConstraints(b2ContactSolver *self) {
    for (int32 i = 0; i < self->m_count; ++i) {
        b2ContactVelocityConstraint *vc = self->m_velocityConstraints + i;
        b2ContactPositionConstraint *pc = self->m_positionConstraints + i;
        float32 radiusA = pc->radiusA;
        float32 radiusB = pc->radiusB;
        b2Manifold *manifold = b2Contact_GetManifold(self->m_contacts[vc->contactIndex]);
        int32 indexA = vc->indexA;
        int32 indexB = vc->indexB;
        float32 mA = vc->invMassA;
        float32 mB = vc->invMassB;
        float32 iA = vc->invIA;
        float32 iB = vc->invIB;
        b2Vec2 localCenterA = pc->localCenterA;
        b2Vec2 localCenterB = pc->localCenterB;
        b2Vec2 cA = self->m_positions[indexA].c;
        float32 aA = self->m_positions[indexA].a;
        b2Vec2 vA = self->m_velocities[indexA].v;
        float32 wA = self->m_velocities[indexA].w;
        b2Vec2 cB = self->m_positions[indexB].c;
        float32 aB = self->m_positions[indexB].a;
        b2Vec2 vB = self->m_velocities[indexB].v;
        float32 wB = self->m_velocities[indexB].w;
        b2Assert((manifold->pointCount > 0));
        b2Transform xfA;
        b2Transform xfB;
        b2Rot_Set(&xfA.q, aA);
        b2Rot_Set(&xfB.q, aB);
        xfA.p = b2_sub(cA, b2Mul_5(xfA.q, localCenterA));
        xfB.p = b2_sub(cB, b2Mul_5(xfB.q, localCenterB));
        b2WorldManifold worldManifold;
        b2WorldManifold_Initialize(&worldManifold, manifold, xfA, radiusA, xfB, radiusB);
        vc->normal = worldManifold.normal;
        int32 pointCount = vc->pointCount;
        for (int32 j = 0; j < pointCount; ++j) {
            b2VelocityConstraintPoint *vcp = vc->points + j;
            vcp->rA = b2_sub(worldManifold.points[j], cA);
            vcp->rB = b2_sub(worldManifold.points[j], cB);
            float32 rnA = b2Cross(vcp->rA, vc->normal);
            float32 rnB = b2Cross(vcp->rB, vc->normal);
            float32 kNormal = mA + mB + iA * rnA * rnA + iB * rnB * rnB;
            vcp->normalMass = kNormal > 0.0f ? 1.0f / kNormal : 0.0f;
            b2Vec2 tangent = b2Cross_2(vc->normal, 1.0f);
            float32 rtA = b2Cross(vcp->rA, tangent);
            float32 rtB = b2Cross(vcp->rB, tangent);
            float32 kTangent = mA + mB + iA * rtA * rtA + iB * rtB * rtB;
            vcp->tangentMass = kTangent > 0.0f ? 1.0f / kTangent : 0.0f;
            vcp->velocityBias = 0.0f;
            float32 vRel = b2Dot(vc->normal, b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, vcp->rB)), vA), b2Cross_3(wA, vcp->rA)));
            if (vRel < -1.0f) {
                vcp->velocityBias = -vc->restitution * vRel;
            }
        }
        if (vc->pointCount == 2 && g_blockSolve) {
            b2VelocityConstraintPoint *vcp1 = vc->points + 0;
            b2VelocityConstraintPoint *vcp2 = vc->points + 1;
            float32 rn1A = b2Cross(vcp1->rA, vc->normal);
            float32 rn1B = b2Cross(vcp1->rB, vc->normal);
            float32 rn2A = b2Cross(vcp2->rA, vc->normal);
            float32 rn2B = b2Cross(vcp2->rB, vc->normal);
            float32 k11 = mA + mB + iA * rn1A * rn1A + iB * rn1B * rn1B;
            float32 k22 = mA + mB + iA * rn2A * rn2A + iB * rn2B * rn2B;
            float32 k12 = mA + mB + iA * rn1A * rn2A + iB * rn1B * rn2B;
            float32 k_maxConditionNumber = 1000.0f;
            if (k11 * k11 < k_maxConditionNumber * (k11 * k22 - k12 * k12)) {
                b2Vec2_Set(&vc->K.ex, k11, k12);
                b2Vec2_Set(&vc->K.ey, k12, k22);
                vc->normalMass = b2Mat22_GetInverse(&vc->K);
            } else {
                vc->pointCount = 1;
            }
        }
    }
}
static void b2ContactSolver_WarmStart(b2ContactSolver *self) {
    for (int32 i = 0; i < self->m_count; ++i) {
        b2ContactVelocityConstraint *vc = self->m_velocityConstraints + i;
        int32 indexA = vc->indexA;
        int32 indexB = vc->indexB;
        float32 mA = vc->invMassA;
        float32 iA = vc->invIA;
        float32 mB = vc->invMassB;
        float32 iB = vc->invIB;
        int32 pointCount = vc->pointCount;
        b2Vec2 vA = self->m_velocities[indexA].v;
        float32 wA = self->m_velocities[indexA].w;
        b2Vec2 vB = self->m_velocities[indexB].v;
        float32 wB = self->m_velocities[indexB].w;
        b2Vec2 normal = vc->normal;
        b2Vec2 tangent = b2Cross_2(normal, 1.0f);
        for (int32 j = 0; j < pointCount; ++j) {
            b2VelocityConstraintPoint *vcp = vc->points + j;
            b2Vec2 P = b2_add(b2_mul(vcp->normalImpulse, normal), b2_mul(vcp->tangentImpulse, tangent));
            wA -= iA * b2Cross(vcp->rA, P);
            b2Vec2_subfrom(&vA, b2_mul(mA, P));
            wB += iB * b2Cross(vcp->rB, P);
            b2Vec2_addto(&vB, b2_mul(mB, P));
        }
        self->m_velocities[indexA].v = vA;
        self->m_velocities[indexA].w = wA;
        self->m_velocities[indexB].v = vB;
        self->m_velocities[indexB].w = wB;
    }
}
static void b2ContactSolver_SolveVelocityConstraints(b2ContactSolver *self) {
    for (int32 i = 0; i < self->m_count; ++i) {
        b2ContactVelocityConstraint *vc = self->m_velocityConstraints + i;
        int32 indexA = vc->indexA;
        int32 indexB = vc->indexB;
        float32 mA = vc->invMassA;
        float32 iA = vc->invIA;
        float32 mB = vc->invMassB;
        float32 iB = vc->invIB;
        int32 pointCount = vc->pointCount;
        b2Vec2 vA = self->m_velocities[indexA].v;
        float32 wA = self->m_velocities[indexA].w;
        b2Vec2 vB = self->m_velocities[indexB].v;
        float32 wB = self->m_velocities[indexB].w;
        b2Vec2 normal = vc->normal;
        b2Vec2 tangent = b2Cross_2(normal, 1.0f);
        float32 friction = vc->friction;
        b2Assert((pointCount == 1 || pointCount == 2));
        for (int32 j = 0; j < pointCount; ++j) {
            b2VelocityConstraintPoint *vcp = vc->points + j;
            b2Vec2 dv = b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, vcp->rB)), vA), b2Cross_3(wA, vcp->rA));
            float32 vt = b2Dot(dv, tangent) - vc->tangentSpeed;
            float32 lambda = vcp->tangentMass * (-vt);
            float32 maxFriction = friction * vcp->normalImpulse;
            float32 newImpulse = b2Clamp(vcp->tangentImpulse + lambda, -maxFriction, maxFriction);
            lambda = newImpulse - vcp->tangentImpulse;
            vcp->tangentImpulse = newImpulse;
            b2Vec2 P = b2_mul(lambda, tangent);
            b2Vec2_subfrom(&vA, b2_mul(mA, P));
            wA -= iA * b2Cross(vcp->rA, P);
            b2Vec2_addto(&vB, b2_mul(mB, P));
            wB += iB * b2Cross(vcp->rB, P);
        }
        if (pointCount == 1 || g_blockSolve == false) {
            for (int32 i = 0; i < pointCount; ++i) {
                b2VelocityConstraintPoint *vcp = vc->points + i;
                b2Vec2 dv = b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, vcp->rB)), vA), b2Cross_3(wA, vcp->rA));
                float32 vn = b2Dot(dv, normal);
                float32 lambda = -vcp->normalMass * (vn - vcp->velocityBias);
                float32 newImpulse = b2Max(vcp->normalImpulse + lambda, 0.0f);
                lambda = newImpulse - vcp->normalImpulse;
                vcp->normalImpulse = newImpulse;
                b2Vec2 P = b2_mul(lambda, normal);
                b2Vec2_subfrom(&vA, b2_mul(mA, P));
                wA -= iA * b2Cross(vcp->rA, P);
                b2Vec2_addto(&vB, b2_mul(mB, P));
                wB += iB * b2Cross(vcp->rB, P);
            }
        } else {
            b2VelocityConstraintPoint *cp1 = vc->points + 0;
            b2VelocityConstraintPoint *cp2 = vc->points + 1;
            b2Vec2 a = b2Vec2_make_2(cp1->normalImpulse, cp2->normalImpulse);
            b2Assert((a.x >= 0.0f && a.y >= 0.0f));
            b2Vec2 dv1 = b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, cp1->rB)), vA), b2Cross_3(wA, cp1->rA));
            b2Vec2 dv2 = b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, cp2->rB)), vA), b2Cross_3(wA, cp2->rA));
            float32 vn1 = b2Dot(dv1, normal);
            float32 vn2 = b2Dot(dv2, normal);
            b2Vec2 b;
            b.x = vn1 - cp1->velocityBias;
            b.y = vn2 - cp2->velocityBias;
            b2Vec2_subfrom(&b, b2Mul(vc->K, a));
            float32 k_errorTol = 0.00100000005f;
            ((void)k_errorTol);
            for (; ; ) {
                b2Vec2 x = b2Vec2_neg((b2Vec2[1]){b2Mul(vc->normalMass, b)});
                if (x.x >= 0.0f && x.y >= 0.0f) {
                    b2Vec2 d = b2_sub(x, a);
                    b2Vec2 P1 = b2_mul(d.x, normal);
                    b2Vec2 P2 = b2_mul(d.y, normal);
                    b2Vec2_subfrom(&vA, b2_mul(mA, (b2_add(P1, P2))));
                    wA -= iA * (b2Cross(cp1->rA, P1) + b2Cross(cp2->rA, P2));
                    b2Vec2_addto(&vB, b2_mul(mB, (b2_add(P1, P2))));
                    wB += iB * (b2Cross(cp1->rB, P1) + b2Cross(cp2->rB, P2));
                    cp1->normalImpulse = x.x;
                    cp2->normalImpulse = x.y;
                    break;
                }
                x.x = -cp1->normalMass * b.x;
                x.y = 0.0f;
                vn1 = 0.0f;
                vn2 = vc->K.ex.y * x.x + b.y;
                if (x.x >= 0.0f && vn2 >= 0.0f) {
                    b2Vec2 d = b2_sub(x, a);
                    b2Vec2 P1 = b2_mul(d.x, normal);
                    b2Vec2 P2 = b2_mul(d.y, normal);
                    b2Vec2_subfrom(&vA, b2_mul(mA, (b2_add(P1, P2))));
                    wA -= iA * (b2Cross(cp1->rA, P1) + b2Cross(cp2->rA, P2));
                    b2Vec2_addto(&vB, b2_mul(mB, (b2_add(P1, P2))));
                    wB += iB * (b2Cross(cp1->rB, P1) + b2Cross(cp2->rB, P2));
                    cp1->normalImpulse = x.x;
                    cp2->normalImpulse = x.y;
                    break;
                }
                x.x = 0.0f;
                x.y = -cp2->normalMass * b.y;
                vn1 = vc->K.ey.x * x.y + b.x;
                vn2 = 0.0f;
                if (x.y >= 0.0f && vn1 >= 0.0f) {
                    b2Vec2 d = b2_sub(x, a);
                    b2Vec2 P1 = b2_mul(d.x, normal);
                    b2Vec2 P2 = b2_mul(d.y, normal);
                    b2Vec2_subfrom(&vA, b2_mul(mA, (b2_add(P1, P2))));
                    wA -= iA * (b2Cross(cp1->rA, P1) + b2Cross(cp2->rA, P2));
                    b2Vec2_addto(&vB, b2_mul(mB, (b2_add(P1, P2))));
                    wB += iB * (b2Cross(cp1->rB, P1) + b2Cross(cp2->rB, P2));
                    cp1->normalImpulse = x.x;
                    cp2->normalImpulse = x.y;
                    break;
                }
                x.x = 0.0f;
                x.y = 0.0f;
                vn1 = b.x;
                vn2 = b.y;
                if (vn1 >= 0.0f && vn2 >= 0.0f) {
                    b2Vec2 d = b2_sub(x, a);
                    b2Vec2 P1 = b2_mul(d.x, normal);
                    b2Vec2 P2 = b2_mul(d.y, normal);
                    b2Vec2_subfrom(&vA, b2_mul(mA, (b2_add(P1, P2))));
                    wA -= iA * (b2Cross(cp1->rA, P1) + b2Cross(cp2->rA, P2));
                    b2Vec2_addto(&vB, b2_mul(mB, (b2_add(P1, P2))));
                    wB += iB * (b2Cross(cp1->rB, P1) + b2Cross(cp2->rB, P2));
                    cp1->normalImpulse = x.x;
                    cp2->normalImpulse = x.y;
                    break;
                }
                break;
            }
        }
        self->m_velocities[indexA].v = vA;
        self->m_velocities[indexA].w = wA;
        self->m_velocities[indexB].v = vB;
        self->m_velocities[indexB].w = wB;
    }
}
static void b2ContactSolver_StoreImpulses(b2ContactSolver *self) {
    for (int32 i = 0; i < self->m_count; ++i) {
        b2ContactVelocityConstraint *vc = self->m_velocityConstraints + i;
        b2Manifold *manifold = b2Contact_GetManifold(self->m_contacts[vc->contactIndex]);
        for (int32 j = 0; j < vc->pointCount; ++j) {
            manifold->points[j].normalImpulse = vc->points[j].normalImpulse;
            manifold->points[j].tangentImpulse = vc->points[j].tangentImpulse;
        }
    }
}
static bool b2ContactSolver_SolvePositionConstraints(b2ContactSolver *self) {
    float32 minSeparation = 0.0f;
    for (int32 i = 0; i < self->m_count; ++i) {
        b2ContactPositionConstraint *pc = self->m_positionConstraints + i;
        int32 indexA = pc->indexA;
        int32 indexB = pc->indexB;
        b2Vec2 localCenterA = pc->localCenterA;
        float32 mA = pc->invMassA;
        float32 iA = pc->invIA;
        b2Vec2 localCenterB = pc->localCenterB;
        float32 mB = pc->invMassB;
        float32 iB = pc->invIB;
        int32 pointCount = pc->pointCount;
        b2Vec2 cA = self->m_positions[indexA].c;
        float32 aA = self->m_positions[indexA].a;
        b2Vec2 cB = self->m_positions[indexB].c;
        float32 aB = self->m_positions[indexB].a;
        for (int32 j = 0; j < pointCount; ++j) {
            b2Transform xfA;
            b2Transform xfB;
            b2Rot_Set(&xfA.q, aA);
            b2Rot_Set(&xfB.q, aB);
            xfA.p = b2_sub(cA, b2Mul_5(xfA.q, localCenterA));
            xfB.p = b2_sub(cB, b2Mul_5(xfB.q, localCenterB));
            b2PositionSolverManifold psm;
            b2PositionSolverManifold_Initialize(&psm, pc, xfA, xfB, j);
            b2Vec2 normal = psm.normal;
            b2Vec2 point = psm.point;
            float32 separation = psm.separation;
            b2Vec2 rA = b2_sub(point, cA);
            b2Vec2 rB = b2_sub(point, cB);
            minSeparation = b2Min(minSeparation, separation);
            float32 C = b2Clamp(0.200000003f * (separation + 0.00499999989f), -0.200000003f, 0.0f);
            float32 rnA = b2Cross(rA, normal);
            float32 rnB = b2Cross(rB, normal);
            float32 K = mA + mB + iA * rnA * rnA + iB * rnB * rnB;
            float32 impulse = K > 0.0f ? -C / K : 0.0f;
            b2Vec2 P = b2_mul(impulse, normal);
            b2Vec2_subfrom(&cA, b2_mul(mA, P));
            aA -= iA * b2Cross(rA, P);
            b2Vec2_addto(&cB, b2_mul(mB, P));
            aB += iB * b2Cross(rB, P);
        }
        self->m_positions[indexA].c = cA;
        self->m_positions[indexA].a = aA;
        self->m_positions[indexB].c = cB;
        self->m_positions[indexB].a = aB;
    }
    return minSeparation >= -3.0f * 0.00499999989f;
}
static bool b2ContactSolver_SolveTOIPositionConstraints(b2ContactSolver *self, int32 toiIndexA, int32 toiIndexB) {
    float32 minSeparation = 0.0f;
    for (int32 i = 0; i < self->m_count; ++i) {
        b2ContactPositionConstraint *pc = self->m_positionConstraints + i;
        int32 indexA = pc->indexA;
        int32 indexB = pc->indexB;
        b2Vec2 localCenterA = pc->localCenterA;
        b2Vec2 localCenterB = pc->localCenterB;
        int32 pointCount = pc->pointCount;
        float32 mA = 0.0f;
        float32 iA = 0.0f;
        if (indexA == toiIndexA || indexA == toiIndexB) {
            mA = pc->invMassA;
            iA = pc->invIA;
        }
        float32 mB = 0.0f;
        float32 iB = 0.0;
        if (indexB == toiIndexA || indexB == toiIndexB) {
            mB = pc->invMassB;
            iB = pc->invIB;
        }
        b2Vec2 cA = self->m_positions[indexA].c;
        float32 aA = self->m_positions[indexA].a;
        b2Vec2 cB = self->m_positions[indexB].c;
        float32 aB = self->m_positions[indexB].a;
        for (int32 j = 0; j < pointCount; ++j) {
            b2Transform xfA;
            b2Transform xfB;
            b2Rot_Set(&xfA.q, aA);
            b2Rot_Set(&xfB.q, aB);
            xfA.p = b2_sub(cA, b2Mul_5(xfA.q, localCenterA));
            xfB.p = b2_sub(cB, b2Mul_5(xfB.q, localCenterB));
            b2PositionSolverManifold psm;
            b2PositionSolverManifold_Initialize(&psm, pc, xfA, xfB, j);
            b2Vec2 normal = psm.normal;
            b2Vec2 point = psm.point;
            float32 separation = psm.separation;
            b2Vec2 rA = b2_sub(point, cA);
            b2Vec2 rB = b2_sub(point, cB);
            minSeparation = b2Min(minSeparation, separation);
            float32 C = b2Clamp(0.75f * (separation + 0.00499999989f), -0.200000003f, 0.0f);
            float32 rnA = b2Cross(rA, normal);
            float32 rnB = b2Cross(rB, normal);
            float32 K = mA + mB + iA * rnA * rnA + iB * rnB * rnB;
            float32 impulse = K > 0.0f ? -C / K : 0.0f;
            b2Vec2 P = b2_mul(impulse, normal);
            b2Vec2_subfrom(&cA, b2_mul(mA, P));
            aA -= iA * b2Cross(rA, P);
            b2Vec2_addto(&cB, b2_mul(mB, P));
            aB += iB * b2Cross(rB, P);
        }
        self->m_positions[indexA].c = cA;
        self->m_positions[indexA].a = aA;
        self->m_positions[indexB].c = cB;
        self->m_positions[indexB].a = aB;
    }
    return minSeparation >= -1.5f * 0.00499999989f;
}
static b2ContactManager *b2ContactManager_ctor(b2ContactManager *self) {
    b2BroadPhase_ctor(&self->m_broadPhase);
    self->m_contactList = NULL;
    self->m_contactCount = 0;
    self->m_contactFilter = &b2_defaultFilter;
    self->m_contactListener = &b2_defaultListener;
    self->m_allocator = NULL;
    return self;
}
static void b2ContactManager_AddPair(b2ContactManager *self, void *proxyUserDataA, void *proxyUserDataB) {
    b2FixtureProxy *proxyA = (b2FixtureProxy *)proxyUserDataA;
    b2FixtureProxy *proxyB = (b2FixtureProxy *)proxyUserDataB;
    b2Fixture *fixtureA = proxyA->fixture;
    b2Fixture *fixtureB = proxyB->fixture;
    int32 indexA = proxyA->childIndex;
    int32 indexB = proxyB->childIndex;
    b2Body *bodyA = b2Fixture_GetBody(fixtureA);
    b2Body *bodyB = b2Fixture_GetBody(fixtureB);
    if (bodyA == bodyB) {
        return;
    }
    b2ContactEdge *edge = b2Body_GetContactList(bodyB);
    while (edge) {
        if (edge->other == bodyA) {
            b2Fixture *fA = b2Contact_GetFixtureA(edge->contact);
            b2Fixture *fB = b2Contact_GetFixtureB(edge->contact);
            int32 iA = b2Contact_GetChildIndexA(edge->contact);
            int32 iB = b2Contact_GetChildIndexB(edge->contact);
            if (fA == fixtureA && fB == fixtureB && iA == indexA && iB == indexB) {
                return;
            }
            if (fA == fixtureB && fB == fixtureA && iA == indexB && iB == indexA) {
                return;
            }
        }
        edge = edge->next;
    }
    if (b2Body_ShouldCollide(bodyB, bodyA) == false) {
        return;
    }
    if (self->m_contactFilter && self->m_contactFilter->vt->ShouldCollide(self->m_contactFilter, fixtureA, fixtureB) == false) {
        return;
    }
    b2Contact *c = b2Contact_Create(fixtureA, indexA, fixtureB, indexB, self->m_allocator);
    if (c == NULL) {
        return;
    }
    fixtureA = b2Contact_GetFixtureA(c);
    fixtureB = b2Contact_GetFixtureB(c);
    indexA = b2Contact_GetChildIndexA(c);
    indexB = b2Contact_GetChildIndexB(c);
    bodyA = b2Fixture_GetBody(fixtureA);
    bodyB = b2Fixture_GetBody(fixtureB);
    c->m_prev = NULL;
    c->m_next = self->m_contactList;
    if (self->m_contactList != NULL) {
        self->m_contactList->m_prev = c;
    }
    self->m_contactList = c;
    c->m_nodeA.contact = c;
    c->m_nodeA.other = bodyB;
    c->m_nodeA.prev = NULL;
    c->m_nodeA.next = bodyA->m_contactList;
    if (bodyA->m_contactList != NULL) {
        bodyA->m_contactList->prev = &c->m_nodeA;
    }
    bodyA->m_contactList = &c->m_nodeA;
    c->m_nodeB.contact = c;
    c->m_nodeB.other = bodyA;
    c->m_nodeB.prev = NULL;
    c->m_nodeB.next = bodyB->m_contactList;
    if (bodyB->m_contactList != NULL) {
        bodyB->m_contactList->prev = &c->m_nodeB;
    }
    bodyB->m_contactList = &c->m_nodeB;
    if (b2Fixture_IsSensor(fixtureA) == false && b2Fixture_IsSensor(fixtureB) == false) {
        b2Body_SetAwake(bodyA, true);
        b2Body_SetAwake(bodyB, true);
    }
    ++self->m_contactCount;
}
static void b2ContactManager_FindNewContacts(b2ContactManager *self) {
    b2BroadPhase_UpdatePairs(&self->m_broadPhase, self);
}
static void b2ContactManager_Destroy(b2ContactManager *self, b2Contact *c) {
    B2_CONTACT_GONE(self, c);
    b2Fixture *fixtureA = b2Contact_GetFixtureA(c);
    b2Fixture *fixtureB = b2Contact_GetFixtureB(c);
    b2Body *bodyA = b2Fixture_GetBody(fixtureA);
    b2Body *bodyB = b2Fixture_GetBody(fixtureB);
    if (self->m_contactListener && b2Contact_IsTouching(c)) {
        self->m_contactListener->vt->EndContact(self->m_contactListener, c);
    }
    if (c->m_prev) {
        c->m_prev->m_next = c->m_next;
    }
    if (c->m_next) {
        c->m_next->m_prev = c->m_prev;
    }
    if (c == self->m_contactList) {
        self->m_contactList = c->m_next;
    }
    if (c->m_nodeA.prev) {
        c->m_nodeA.prev->next = c->m_nodeA.next;
    }
    if (c->m_nodeA.next) {
        c->m_nodeA.next->prev = c->m_nodeA.prev;
    }
    if (&c->m_nodeA == bodyA->m_contactList) {
        bodyA->m_contactList = c->m_nodeA.next;
    }
    if (c->m_nodeB.prev) {
        c->m_nodeB.prev->next = c->m_nodeB.next;
    }
    if (c->m_nodeB.next) {
        c->m_nodeB.next->prev = c->m_nodeB.prev;
    }
    if (&c->m_nodeB == bodyB->m_contactList) {
        bodyB->m_contactList = c->m_nodeB.next;
    }
    b2Contact_Destroy_2(c, self->m_allocator);
    --self->m_contactCount;
}
static void b2ContactManager_Collide(b2ContactManager *self) {
    b2Contact *c = self->m_contactList;
    while (c) {
        b2Fixture *fixtureA = b2Contact_GetFixtureA(c);
        b2Fixture *fixtureB = b2Contact_GetFixtureB(c);
        int32 indexA = b2Contact_GetChildIndexA(c);
        int32 indexB = b2Contact_GetChildIndexB(c);
        b2Body *bodyA = b2Fixture_GetBody(fixtureA);
        b2Body *bodyB = b2Fixture_GetBody(fixtureB);
        if (c->m_flags & b2Contact_e_filterFlag) {
            if (b2Body_ShouldCollide(bodyB, bodyA) == false) {
                b2Contact *cNuke = c;
                c = b2Contact_GetNext(cNuke);
                b2ContactManager_Destroy(self, cNuke);
                continue;
            }
            if (self->m_contactFilter && self->m_contactFilter->vt->ShouldCollide(self->m_contactFilter, fixtureA, fixtureB) == false) {
                b2Contact *cNuke = c;
                c = b2Contact_GetNext(cNuke);
                b2ContactManager_Destroy(self, cNuke);
                continue;
            }
            c->m_flags &= ~b2Contact_e_filterFlag;
        }
        bool activeA = b2Body_IsAwake(bodyA) && bodyA->m_type != b2_staticBody;
        bool activeB = b2Body_IsAwake(bodyB) && bodyB->m_type != b2_staticBody;
        if (activeA == false && activeB == false) {
            c = b2Contact_GetNext(c);
            continue;
        }
        int32 proxyIdA = fixtureA->m_proxies[indexA].proxyId;
        int32 proxyIdB = fixtureB->m_proxies[indexB].proxyId;
        bool overlap = b2BroadPhase_TestOverlap(&self->m_broadPhase, proxyIdA, proxyIdB);
        if (overlap == false) {
            b2Contact *cNuke = c;
            c = b2Contact_GetNext(cNuke);
            b2ContactManager_Destroy(self, cNuke);
            continue;
        }
        b2Contact_Update(c, self->m_contactListener);
        c = b2Contact_GetNext(c);
    }
}
static void b2ContactManager_dtor(b2ContactManager *self) {
    b2BroadPhase_dtor(&self->m_broadPhase);
}
static b2World *b2World_ctor(b2World *self, b2Vec2 gravity) {
    b2BlockAllocator_ctor(&self->m_blockAllocator);
    b2StackAllocator_ctor(&self->m_stackAllocator);
    b2ContactManager_ctor(&self->m_contactManager);
    self->m_destructionListener = NULL;
    self->g_debugDraw = NULL;
    self->m_bodyList = NULL;
    self->m_jointList = NULL;
    self->m_bodyCount = 0;
    self->m_jointCount = 0;
    self->m_warmStarting = true;
    self->m_continuousPhysics = true;
    self->m_subStepping = false;
    self->m_stepComplete = true;
    self->m_allowSleep = true;
    self->m_gravity = gravity;
    self->m_flags = b2World_e_clearForces;
    self->m_inv_dt0 = 0.0f;
    self->m_contactManager.m_allocator = &self->m_blockAllocator;
    memset(&self->m_profile, 0, (int32)sizeof(b2Profile));
    return self;
}
static void b2World_dtor(b2World *self) {
    b2Body *b = self->m_bodyList;
    while (b) {
        b2Body *bNext = b->m_next;
        b2Fixture *f = b->m_fixtureList;
        while (f) {
            b2Fixture *fNext = f->m_next;
            f->m_proxyCount = 0;
            b2Fixture_Destroy(f, &self->m_blockAllocator);
            f = fNext;
        }
        b = bNext;
    }
    b2ContactManager_dtor(&self->m_contactManager);
    b2StackAllocator_dtor(&self->m_stackAllocator);
    b2BlockAllocator_dtor(&self->m_blockAllocator);
}
static void b2World_SetDestructionListener(b2World *self, b2DestructionListener *listener) {
    self->m_destructionListener = listener;
}
static void b2World_SetContactFilter(b2World *self, b2ContactFilter *filter) {
    self->m_contactManager.m_contactFilter = filter;
}
static void b2World_SetContactListener(b2World *self, b2ContactListener *listener) {
    self->m_contactManager.m_contactListener = listener;
}
static b2Body *b2World_CreateBody(b2World *self, b2BodyDef *def) {
    b2Assert((b2World_IsLocked(self) == false));
    if (b2World_IsLocked(self)) {
        return NULL;
    }
    void *mem = b2BlockAllocator_Allocate(&self->m_blockAllocator, (int32)sizeof(b2Body));
    b2Body *b = b2Body_ctor((b2Body *)mem, def, self);
    b->m_prev = NULL;
    b->m_next = self->m_bodyList;
    if (self->m_bodyList) {
        self->m_bodyList->m_prev = b;
    }
    self->m_bodyList = b;
    ++self->m_bodyCount;
    return b;
}
static void b2World_DestroyBody(b2World *self, b2Body *b) {
    b2Assert((self->m_bodyCount > 0));
    b2Assert((b2World_IsLocked(self) == false));
    if (b2World_IsLocked(self)) {
        return;
    }
    b2JointEdge *je = b->m_jointList;
    while (je) {
        b2JointEdge *je0 = je;
        je = je->next;
        if (self->m_destructionListener) {
            self->m_destructionListener->vt->SayGoodbye(self->m_destructionListener, je0->joint);
        }
        b2World_DestroyJoint(self, je0->joint);
        b->m_jointList = je;
    }
    b->m_jointList = NULL;
    b2ContactEdge *ce = b->m_contactList;
    while (ce) {
        b2ContactEdge *ce0 = ce;
        ce = ce->next;
        b2ContactManager_Destroy(&self->m_contactManager, ce0->contact);
    }
    b->m_contactList = NULL;
    b2Fixture *f = b->m_fixtureList;
    while (f) {
        b2Fixture *f0 = f;
        f = f->m_next;
        if (self->m_destructionListener) {
            self->m_destructionListener->vt->SayGoodbye_2(self->m_destructionListener, f0);
        }
        b2Fixture_DestroyProxies(f0, &self->m_contactManager.m_broadPhase);
        b2Fixture_Destroy(f0, &self->m_blockAllocator);
        b2Fixture_dtor(f0);
        b2BlockAllocator_Free(&self->m_blockAllocator, f0, (int32)sizeof(b2Fixture));
        b->m_fixtureList = f;
        b->m_fixtureCount -= 1;
    }
    b->m_fixtureList = NULL;
    b->m_fixtureCount = 0;
    if (b->m_prev) {
        b->m_prev->m_next = b->m_next;
    }
    if (b->m_next) {
        b->m_next->m_prev = b->m_prev;
    }
    if (b == self->m_bodyList) {
        self->m_bodyList = b->m_next;
    }
    --self->m_bodyCount;
    b2Body_dtor(b);
    b2BlockAllocator_Free(&self->m_blockAllocator, b, (int32)sizeof(b2Body));
}
static b2Joint *b2World_CreateJoint(b2World *self, b2JointDef *def) {
    b2Assert((b2World_IsLocked(self) == false));
    if (b2World_IsLocked(self)) {
        return NULL;
    }
    b2Joint *j = b2Joint_Create(def, &self->m_blockAllocator);
    j->m_prev = NULL;
    j->m_next = self->m_jointList;
    if (self->m_jointList) {
        self->m_jointList->m_prev = j;
    }
    self->m_jointList = j;
    ++self->m_jointCount;
    j->m_edgeA.joint = j;
    j->m_edgeA.other = j->m_bodyB;
    j->m_edgeA.prev = NULL;
    j->m_edgeA.next = j->m_bodyA->m_jointList;
    if (j->m_bodyA->m_jointList) {
        j->m_bodyA->m_jointList->prev = &j->m_edgeA;
    }
    j->m_bodyA->m_jointList = &j->m_edgeA;
    j->m_edgeB.joint = j;
    j->m_edgeB.other = j->m_bodyA;
    j->m_edgeB.prev = NULL;
    j->m_edgeB.next = j->m_bodyB->m_jointList;
    if (j->m_bodyB->m_jointList) {
        j->m_bodyB->m_jointList->prev = &j->m_edgeB;
    }
    j->m_bodyB->m_jointList = &j->m_edgeB;
    b2Body *bodyA = def->bodyA;
    b2Body *bodyB = def->bodyB;
    if (def->collideConnected == false) {
        b2ContactEdge *edge = b2Body_GetContactList(bodyB);
        while (edge) {
            if (edge->other == bodyA) {
                b2Contact_FlagForFiltering(edge->contact);
            }
            edge = edge->next;
        }
    }
    return j;
}
static void b2World_DestroyJoint(b2World *self, b2Joint *j) {
    b2Assert((b2World_IsLocked(self) == false));
    if (b2World_IsLocked(self)) {
        return;
    }
    bool collideConnected = j->m_collideConnected;
    if (j->m_prev) {
        j->m_prev->m_next = j->m_next;
    }
    if (j->m_next) {
        j->m_next->m_prev = j->m_prev;
    }
    if (j == self->m_jointList) {
        self->m_jointList = j->m_next;
    }
    b2Body *bodyA = j->m_bodyA;
    b2Body *bodyB = j->m_bodyB;
    b2Body_SetAwake(bodyA, true);
    b2Body_SetAwake(bodyB, true);
    if (j->m_edgeA.prev) {
        j->m_edgeA.prev->next = j->m_edgeA.next;
    }
    if (j->m_edgeA.next) {
        j->m_edgeA.next->prev = j->m_edgeA.prev;
    }
    if (&j->m_edgeA == bodyA->m_jointList) {
        bodyA->m_jointList = j->m_edgeA.next;
    }
    j->m_edgeA.prev = NULL;
    j->m_edgeA.next = NULL;
    if (j->m_edgeB.prev) {
        j->m_edgeB.prev->next = j->m_edgeB.next;
    }
    if (j->m_edgeB.next) {
        j->m_edgeB.next->prev = j->m_edgeB.prev;
    }
    if (&j->m_edgeB == bodyB->m_jointList) {
        bodyB->m_jointList = j->m_edgeB.next;
    }
    j->m_edgeB.prev = NULL;
    j->m_edgeB.next = NULL;
    b2Joint_Destroy(j, &self->m_blockAllocator);
    b2Assert((self->m_jointCount > 0));
    --self->m_jointCount;
    if (collideConnected == false) {
        b2ContactEdge *edge = b2Body_GetContactList(bodyB);
        while (edge) {
            if (edge->other == bodyA) {
                b2Contact_FlagForFiltering(edge->contact);
            }
            edge = edge->next;
        }
    }
}
static void b2World_Step(b2World *self, float32 dt, int32 velocityIterations, int32 positionIterations) {
    b2Timer stepTimer;
    if (self->m_flags & b2World_e_newFixture) {
        b2ContactManager_FindNewContacts(&self->m_contactManager);
        self->m_flags &= ~b2World_e_newFixture;
    }
    self->m_flags |= b2World_e_locked;
    b2TimeStep step;
    step.dt = dt;
    step.velocityIterations = velocityIterations;
    step.positionIterations = positionIterations;
    if (dt > 0.0f) {
        step.inv_dt = 1.0f / dt;
    } else {
        step.inv_dt = 0.0f;
    }
    step.dtRatio = self->m_inv_dt0 * dt;
    step.warmStarting = self->m_warmStarting;
    {
        b2Timer timer;
        b2ContactManager_Collide(&self->m_contactManager);
        self->m_profile.collide = b2Timer_GetMilliseconds(&timer);
    }
    if (self->m_stepComplete && step.dt > 0.0f) {
        b2Timer timer;
        b2World_Solve(self, &step);
        self->m_profile.solve = b2Timer_GetMilliseconds(&timer);
    }
    if (self->m_continuousPhysics && step.dt > 0.0f) {
        b2Timer timer;
        b2World_SolveTOI(self, &step);
        self->m_profile.solveTOI = b2Timer_GetMilliseconds(&timer);
    }
    if (step.dt > 0.0f) {
        self->m_inv_dt0 = step.inv_dt;
    }
    if (self->m_flags & b2World_e_clearForces) {
        b2World_ClearForces(self);
    }
    self->m_flags &= ~b2World_e_locked;
    self->m_profile.step = b2Timer_GetMilliseconds(&stepTimer);
}
static void b2World_ClearForces(b2World *self) {
    for (b2Body *body = self->m_bodyList; body; body = b2Body_GetNext(body)) {
        b2Vec2_SetZero(&body->m_force);
        body->m_torque = 0.0f;
    }
}
static void b2World_QueryAABB(b2World *self, b2QueryCallback *callback, b2AABB aabb) {
    b2WorldQueryWrapper wrapper;
    wrapper.broadPhase = &self->m_contactManager.m_broadPhase;
    wrapper.callback = callback;
    b2BroadPhase_Query(&self->m_contactManager.m_broadPhase, &wrapper, aabb);
}
static void b2World_RayCast(b2World *self, b2RayCastCallback *callback, b2Vec2 point1, b2Vec2 point2) {
    b2WorldRayCastWrapper wrapper;
    wrapper.broadPhase = &self->m_contactManager.m_broadPhase;
    wrapper.callback = callback;
    b2RayCastInput input;
    input.maxFraction = 1.0f;
    input.p1 = point1;
    input.p2 = point2;
    b2BroadPhase_RayCast(&self->m_contactManager.m_broadPhase, &wrapper, input);
}
static b2Body *b2World_GetBodyList(b2World *self) {
    return self->m_bodyList;
}
static b2Joint *b2World_GetJointList(b2World *self) {
    return self->m_jointList;
}
static b2Contact *b2World_GetContactList(b2World *self) {
    return self->m_contactManager.m_contactList;
}
static void b2World_SetAllowSleeping(b2World *self, bool flag) {
    if (flag == self->m_allowSleep) {
        return;
    }
    self->m_allowSleep = flag;
    if (self->m_allowSleep == false) {
        for (b2Body *b = self->m_bodyList; b; b = b->m_next) {
            b2Body_SetAwake(b, true);
        }
    }
}
static bool b2World_GetAllowSleeping(b2World *self) {
    return self->m_allowSleep;
}
static int32 b2World_GetBodyCount(b2World *self) {
    return self->m_bodyCount;
}
static int32 b2World_GetJointCount(b2World *self) {
    return self->m_jointCount;
}
static int32 b2World_GetContactCount(b2World *self) {
    return self->m_contactManager.m_contactCount;
}
static void b2World_SetGravity(b2World *self, b2Vec2 gravity) {
    self->m_gravity = gravity;
}
static b2Vec2 b2World_GetGravity(b2World *self) {
    return self->m_gravity;
}
static bool b2World_IsLocked(b2World *self) {
    return (self->m_flags & b2World_e_locked) == b2World_e_locked;
}
static void b2World_ShiftOrigin(b2World *self, b2Vec2 newOrigin) {
    b2Assert(((self->m_flags & b2World_e_locked) == 0));
    if ((self->m_flags & b2World_e_locked) == b2World_e_locked) {
        return;
    }
    for (b2Body *b = self->m_bodyList; b; b = b->m_next) {
        b2Vec2_subfrom(&b->m_xf.p, newOrigin);
        b2Vec2_subfrom(&b->m_sweep.c0, newOrigin);
        b2Vec2_subfrom(&b->m_sweep.c, newOrigin);
    }
    for (b2Joint *j = self->m_jointList; j; j = j->m_next) {
        j->vt->ShiftOrigin(j, newOrigin);
    }
    b2BroadPhase_ShiftOrigin(&self->m_contactManager.m_broadPhase, newOrigin);
}
static void b2World_Solve(b2World *self, b2TimeStep *step) {
    self->m_profile.solveInit = 0.0f;
    self->m_profile.solveVelocity = 0.0f;
    self->m_profile.solvePosition = 0.0f;
    b2Island island;
    b2Island_ctor(&island, self->m_bodyCount, self->m_contactManager.m_contactCount, self->m_jointCount, &self->m_stackAllocator, self->m_contactManager.m_contactListener);
    for (b2Body *b = self->m_bodyList; b; b = b->m_next) {
        b->m_flags &= ~b2Body_e_islandFlag;
    }
    for (b2Contact *c = self->m_contactManager.m_contactList; c; c = c->m_next) {
        c->m_flags &= ~b2Contact_e_islandFlag;
    }
    for (b2Joint *j = self->m_jointList; j; j = j->m_next) {
        j->m_islandFlag = false;
    }
    int32 stackSize = self->m_bodyCount;
    b2Body **stack = (b2Body **)(b2StackAllocator_Allocate(&self->m_stackAllocator, stackSize * (int32)sizeof(b2Body *)));
    for (b2Body *seed = self->m_bodyList; seed; seed = seed->m_next) {
        if (seed->m_flags & b2Body_e_islandFlag) {
            continue;
        }
        if (b2Body_IsAwake(seed) == false || b2Body_IsActive(seed) == false) {
            continue;
        }
        if (b2Body_GetType(seed) == b2_staticBody) {
            continue;
        }
        b2Island_Clear(&island);
        int32 stackCount = 0;
        stack[stackCount++] = seed;
        seed->m_flags |= b2Body_e_islandFlag;
        while (stackCount > 0) {
            b2Body *b = stack[--stackCount];
            b2Assert((b2Body_IsActive(b) == true));
            b2Island_Add(&island, b);
            b2Body_SetAwake(b, true);
            if (b2Body_GetType(b) == b2_staticBody) {
                continue;
            }
            for (b2ContactEdge *ce = b->m_contactList; ce; ce = ce->next) {
                b2Contact *contact = ce->contact;
                if (contact->m_flags & b2Contact_e_islandFlag) {
                    continue;
                }
                if (b2Contact_IsEnabled(contact) == false || b2Contact_IsTouching(contact) == false) {
                    continue;
                }
                bool sensorA = contact->m_fixtureA->m_isSensor;
                bool sensorB = contact->m_fixtureB->m_isSensor;
                if (sensorA || sensorB) {
                    continue;
                }
                b2Island_Add_2(&island, contact);
                contact->m_flags |= b2Contact_e_islandFlag;
                b2Body *other = ce->other;
                if (other->m_flags & b2Body_e_islandFlag) {
                    continue;
                }
                b2Assert((stackCount < stackSize));
                stack[stackCount++] = other;
                other->m_flags |= b2Body_e_islandFlag;
            }
            for (b2JointEdge *je = b->m_jointList; je; je = je->next) {
                if (je->joint->m_islandFlag == true) {
                    continue;
                }
                b2Body *other = je->other;
                if (b2Body_IsActive(other) == false) {
                    continue;
                }
                b2Island_Add_3(&island, je->joint);
                je->joint->m_islandFlag = true;
                if (other->m_flags & b2Body_e_islandFlag) {
                    continue;
                }
                b2Assert((stackCount < stackSize));
                stack[stackCount++] = other;
                other->m_flags |= b2Body_e_islandFlag;
            }
        }
        b2Profile profile;
        b2Island_Solve(&island, &profile, step, self->m_gravity, self->m_allowSleep);
        self->m_profile.solveInit += profile.solveInit;
        self->m_profile.solveVelocity += profile.solveVelocity;
        self->m_profile.solvePosition += profile.solvePosition;
        for (int32 i = 0; i < island.m_bodyCount; ++i) {
            b2Body *b = island.m_bodies[i];
            if (b2Body_GetType(b) == b2_staticBody) {
                b->m_flags &= ~b2Body_e_islandFlag;
            }
        }
    }
    b2StackAllocator_Free(&self->m_stackAllocator, stack);
    {
        b2Timer timer;
        for (b2Body *b = self->m_bodyList; b; b = b2Body_GetNext(b)) {
            if ((b->m_flags & b2Body_e_islandFlag) == 0) {
                continue;
            }
            if (b2Body_GetType(b) == b2_staticBody) {
                continue;
            }
            b2Body_SynchronizeFixtures(b);
        }
        b2ContactManager_FindNewContacts(&self->m_contactManager);
        self->m_profile.broadphase = b2Timer_GetMilliseconds(&timer);
    }
    b2Island_dtor(&island);
}
static void b2World_SolveTOI(b2World *self, b2TimeStep *step) {
    b2Island island;
    b2Island_ctor(&island, 2 * 32, 32, 0, &self->m_stackAllocator, self->m_contactManager.m_contactListener);
    if (self->m_stepComplete) {
        for (b2Body *b = self->m_bodyList; b; b = b->m_next) {
            b->m_flags &= ~b2Body_e_islandFlag;
            b->m_sweep.alpha0 = 0.0f;
        }
        for (b2Contact *c = self->m_contactManager.m_contactList; c; c = c->m_next) {
            c->m_flags &= ~(b2Contact_e_toiFlag | b2Contact_e_islandFlag);
            c->m_toiCount = 0;
            c->m_toi = 1.0f;
        }
    }
    for (; ; ) {
        b2Contact *minContact = NULL;
        float32 minAlpha = 1.0f;
        for (b2Contact *c = self->m_contactManager.m_contactList; c; c = c->m_next) {
            if (b2Contact_IsEnabled(c) == false) {
                continue;
            }
            if (c->m_toiCount > 8) {
                continue;
            }
            float32 alpha = 1.0f;
            if (c->m_flags & b2Contact_e_toiFlag) {
                alpha = c->m_toi;
            } else {
                b2Fixture *fA = b2Contact_GetFixtureA(c);
                b2Fixture *fB = b2Contact_GetFixtureB(c);
                if (b2Fixture_IsSensor(fA) || b2Fixture_IsSensor(fB)) {
                    continue;
                }
                b2Body *bA = b2Fixture_GetBody(fA);
                b2Body *bB = b2Fixture_GetBody(fB);
                int32 typeA = bA->m_type;
                int32 typeB = bB->m_type;
                b2Assert((typeA == b2_dynamicBody || typeB == b2_dynamicBody));
                bool activeA = b2Body_IsAwake(bA) && typeA != b2_staticBody;
                bool activeB = b2Body_IsAwake(bB) && typeB != b2_staticBody;
                if (activeA == false && activeB == false) {
                    continue;
                }
                bool collideA = b2Body_IsBullet(bA) || typeA != b2_dynamicBody;
                bool collideB = b2Body_IsBullet(bB) || typeB != b2_dynamicBody;
                if (collideA == false && collideB == false) {
                    continue;
                }
                float32 alpha0 = bA->m_sweep.alpha0;
                if (bA->m_sweep.alpha0 < bB->m_sweep.alpha0) {
                    alpha0 = bB->m_sweep.alpha0;
                    b2Sweep_Advance(&bA->m_sweep, alpha0);
                } else if (bB->m_sweep.alpha0 < bA->m_sweep.alpha0) {
                    alpha0 = bA->m_sweep.alpha0;
                    b2Sweep_Advance(&bB->m_sweep, alpha0);
                }
                b2Assert((alpha0 < 1.0f));
                int32 indexA = b2Contact_GetChildIndexA(c);
                int32 indexB = b2Contact_GetChildIndexB(c);
                b2TOIInput input;
                b2TOIInput_ctor(&input);
                b2DistanceProxy_Set(&input.proxyA, b2Fixture_GetShape(fA), indexA);
                b2DistanceProxy_Set(&input.proxyB, b2Fixture_GetShape(fB), indexB);
                input.sweepA = bA->m_sweep;
                input.sweepB = bB->m_sweep;
                input.tMax = 1.0f;
                b2TOIOutput output;
                b2TimeOfImpact(&output, &input);
                float32 beta = output.t;
                if (output.state == b2TOIOutput_e_touching) {
                    alpha = b2Min(alpha0 + (1.0f - alpha0) * beta, 1.0f);
                } else {
                    alpha = 1.0f;
                }
                c->m_toi = alpha;
                c->m_flags |= b2Contact_e_toiFlag;
            }
            if (alpha < minAlpha) {
                minContact = c;
                minAlpha = alpha;
            }
        }
        if (minContact == NULL || 1.0f - 10.0f * 1.1920929E-7f < minAlpha) {
            self->m_stepComplete = true;
            break;
        }
        b2Fixture *fA = b2Contact_GetFixtureA(minContact);
        b2Fixture *fB = b2Contact_GetFixtureB(minContact);
        b2Body *bA = b2Fixture_GetBody(fA);
        b2Body *bB = b2Fixture_GetBody(fB);
        b2Sweep backup1 = bA->m_sweep;
        b2Sweep backup2 = bB->m_sweep;
        b2Body_Advance(bA, minAlpha);
        b2Body_Advance(bB, minAlpha);
        b2Contact_Update(minContact, self->m_contactManager.m_contactListener);
        minContact->m_flags &= ~b2Contact_e_toiFlag;
        ++minContact->m_toiCount;
        if (b2Contact_IsEnabled(minContact) == false || b2Contact_IsTouching(minContact) == false) {
            b2Contact_SetEnabled(minContact, false);
            bA->m_sweep = backup1;
            bB->m_sweep = backup2;
            b2Body_SynchronizeTransform(bA);
            b2Body_SynchronizeTransform(bB);
            continue;
        }
        b2Body_SetAwake(bA, true);
        b2Body_SetAwake(bB, true);
        b2Island_Clear(&island);
        b2Island_Add(&island, bA);
        b2Island_Add(&island, bB);
        b2Island_Add_2(&island, minContact);
        bA->m_flags |= b2Body_e_islandFlag;
        bB->m_flags |= b2Body_e_islandFlag;
        minContact->m_flags |= b2Contact_e_islandFlag;
        b2Body *bodies[2] = {bA, bB};
        for (int32 i = 0; i < 2; ++i) {
            b2Body *body = bodies[i];
            if (body->m_type == b2_dynamicBody) {
                for (b2ContactEdge *ce = body->m_contactList; ce; ce = ce->next) {
                    if (island.m_bodyCount == island.m_bodyCapacity) {
                        break;
                    }
                    if (island.m_contactCount == island.m_contactCapacity) {
                        break;
                    }
                    b2Contact *contact = ce->contact;
                    if (contact->m_flags & b2Contact_e_islandFlag) {
                        continue;
                    }
                    b2Body *other = ce->other;
                    if (other->m_type == b2_dynamicBody && b2Body_IsBullet(body) == false && b2Body_IsBullet(other) == false) {
                        continue;
                    }
                    bool sensorA = contact->m_fixtureA->m_isSensor;
                    bool sensorB = contact->m_fixtureB->m_isSensor;
                    if (sensorA || sensorB) {
                        continue;
                    }
                    b2Sweep backup = other->m_sweep;
                    if ((other->m_flags & b2Body_e_islandFlag) == 0) {
                        b2Body_Advance(other, minAlpha);
                    }
                    b2Contact_Update(contact, self->m_contactManager.m_contactListener);
                    if (b2Contact_IsEnabled(contact) == false) {
                        other->m_sweep = backup;
                        b2Body_SynchronizeTransform(other);
                        continue;
                    }
                    if (b2Contact_IsTouching(contact) == false) {
                        other->m_sweep = backup;
                        b2Body_SynchronizeTransform(other);
                        continue;
                    }
                    contact->m_flags |= b2Contact_e_islandFlag;
                    b2Island_Add_2(&island, contact);
                    if (other->m_flags & b2Body_e_islandFlag) {
                        continue;
                    }
                    other->m_flags |= b2Body_e_islandFlag;
                    if (other->m_type != b2_staticBody) {
                        b2Body_SetAwake(other, true);
                    }
                    b2Island_Add(&island, other);
                }
            }
        }
        b2TimeStep subStep;
        subStep.dt = (1.0f - minAlpha) * step->dt;
        subStep.inv_dt = 1.0f / subStep.dt;
        subStep.dtRatio = 1.0f;
        subStep.positionIterations = 20;
        subStep.velocityIterations = step->velocityIterations;
        subStep.warmStarting = false;
        b2Island_SolveTOI(&island, &subStep, bA->m_islandIndex, bB->m_islandIndex);
        for (int32 i = 0; i < island.m_bodyCount; ++i) {
            b2Body *body = island.m_bodies[i];
            body->m_flags &= ~b2Body_e_islandFlag;
            if (body->m_type != b2_dynamicBody) {
                continue;
            }
            b2Body_SynchronizeFixtures(body);
            for (b2ContactEdge *ce = body->m_contactList; ce; ce = ce->next) {
                ce->contact->m_flags &= ~(b2Contact_e_toiFlag | b2Contact_e_islandFlag);
            }
        }
        b2ContactManager_FindNewContacts(&self->m_contactManager);
        if (self->m_subStepping) {
            self->m_stepComplete = false;
            break;
        }
    }
    b2Island_dtor(&island);
}
static void b2PositionSolverManifold_Initialize(b2PositionSolverManifold *self, b2ContactPositionConstraint *pc, b2Transform xfA, b2Transform xfB, int32 index) {
    b2Assert((pc->pointCount > 0));
    switch (pc->type) {
        case b2Manifold_e_circles:
            {
                b2Vec2 pointA = b2Mul_6(xfA, pc->localPoint);
                b2Vec2 pointB = b2Mul_6(xfB, pc->localPoints[0]);
                self->normal = b2_sub(pointB, pointA);
                b2Vec2_Normalize(&self->normal);
                self->point = b2_mul(0.5f, (b2_add(pointA, pointB)));
                self->separation = b2Dot(b2_sub(pointB, pointA), self->normal) - pc->radiusA - pc->radiusB;
            }
        break;
        case b2Manifold_e_faceA:
            {
                self->normal = b2Mul_5(xfA.q, pc->localNormal);
                b2Vec2 planePoint = b2Mul_6(xfA, pc->localPoint);
                b2Vec2 clipPoint = b2Mul_6(xfB, pc->localPoints[index]);
                self->separation = b2Dot(b2_sub(clipPoint, planePoint), self->normal) - pc->radiusA - pc->radiusB;
                self->point = clipPoint;
            }
        break;
        case b2Manifold_e_faceB:
            {
                self->normal = b2Mul_5(xfB.q, pc->localNormal);
                b2Vec2 planePoint = b2Mul_6(xfB, pc->localPoint);
                b2Vec2 clipPoint = b2Mul_6(xfA, pc->localPoints[index]);
                self->separation = b2Dot(b2_sub(clipPoint, planePoint), self->normal) - pc->radiusA - pc->radiusB;
                self->point = clipPoint;
                self->normal = b2Vec2_neg(&self->normal);
            }
        break;
    }
}
static b2JointDef *b2JointDef_ctor(b2JointDef *self) {
    self->type = e_unknownJoint;
    self->userData = NULL;
    self->bodyA = NULL;
    self->bodyB = NULL;
    self->collideConnected = false;
    return self;
}
static int32 b2Joint_GetType(b2Joint *self) {
    return self->m_type;
}
static b2Body *b2Joint_GetBodyA(b2Joint *self) {
    return self->m_bodyA;
}
static b2Body *b2Joint_GetBodyB(b2Joint *self) {
    return self->m_bodyB;
}
static b2Joint *b2Joint_GetNext(b2Joint *self) {
    return self->m_next;
}
static void *b2Joint_GetUserData(b2Joint *self) {
    return self->m_userData;
}
static bool b2Joint_GetCollideConnected(b2Joint *self) {
    return self->m_collideConnected;
}
static void b2Joint_Dump(b2Joint *self) {
    b2Log("// Dump is not supported for this joint type.\n");
}
static void b2Joint_ShiftOrigin(b2Joint *self, b2Vec2 newOrigin) {
    ((void)newOrigin);
}
static b2Joint *b2Joint_Create(b2JointDef *def, b2BlockAllocator *allocator) {
    b2Joint *joint = NULL;
    switch (def->type) {
        case e_distanceJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2DistanceJoint));
                joint = ((b2Joint *)(b2DistanceJoint_ctor((b2DistanceJoint *)mem, ((b2DistanceJointDef *)def))));
            }
        break;
        case e_mouseJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2MouseJoint));
                joint = ((b2Joint *)(b2MouseJoint_ctor((b2MouseJoint *)mem, ((b2MouseJointDef *)def))));
            }
        break;
        case e_prismaticJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2PrismaticJoint));
                joint = ((b2Joint *)(b2PrismaticJoint_ctor((b2PrismaticJoint *)mem, ((b2PrismaticJointDef *)def))));
            }
        break;
        case e_revoluteJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2RevoluteJoint));
                joint = ((b2Joint *)(b2RevoluteJoint_ctor((b2RevoluteJoint *)mem, ((b2RevoluteJointDef *)def))));
            }
        break;
        case e_pulleyJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2PulleyJoint));
                joint = ((b2Joint *)(b2PulleyJoint_ctor((b2PulleyJoint *)mem, ((b2PulleyJointDef *)def))));
            }
        break;
        case e_gearJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2GearJoint));
                joint = ((b2Joint *)(b2GearJoint_ctor((b2GearJoint *)mem, ((b2GearJointDef *)def))));
            }
        break;
        case e_wheelJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2WheelJoint));
                joint = ((b2Joint *)(b2WheelJoint_ctor((b2WheelJoint *)mem, ((b2WheelJointDef *)def))));
            }
        break;
        case e_weldJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2WeldJoint));
                joint = ((b2Joint *)(b2WeldJoint_ctor((b2WeldJoint *)mem, ((b2WeldJointDef *)def))));
            }
        break;
        case e_frictionJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2FrictionJoint));
                joint = ((b2Joint *)(b2FrictionJoint_ctor((b2FrictionJoint *)mem, ((b2FrictionJointDef *)def))));
            }
        break;
        case e_ropeJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2RopeJoint));
                joint = ((b2Joint *)(b2RopeJoint_ctor((b2RopeJoint *)mem, ((b2RopeJointDef *)def))));
            }
        break;
        case e_motorJoint:
            {
                void *mem = b2BlockAllocator_Allocate(allocator, (int32)sizeof(b2MotorJoint));
                joint = ((b2Joint *)(b2MotorJoint_ctor((b2MotorJoint *)mem, ((b2MotorJointDef *)def))));
            }
        break;
        default:
            b2Assert(false);
        break;
    }
    return joint;
}
static void b2Joint_Destroy(b2Joint *joint, b2BlockAllocator *allocator) {
    joint->vt->dtor(joint);
    switch (joint->m_type) {
        case e_distanceJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2DistanceJoint));
        break;
        case e_mouseJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2MouseJoint));
        break;
        case e_prismaticJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2PrismaticJoint));
        break;
        case e_revoluteJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2RevoluteJoint));
        break;
        case e_pulleyJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2PulleyJoint));
        break;
        case e_gearJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2GearJoint));
        break;
        case e_wheelJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2WheelJoint));
        break;
        case e_weldJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2WeldJoint));
        break;
        case e_frictionJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2FrictionJoint));
        break;
        case e_ropeJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2RopeJoint));
        break;
        case e_motorJoint:
            b2BlockAllocator_Free(allocator, joint, (int32)sizeof(b2MotorJoint));
        break;
        default:
            b2Assert(false);
        break;
    }
}
static b2Joint *b2Joint_ctor(b2Joint *self, b2JointDef *def) {
    self->vt = &b2Joint_vt;
    b2Assert((def->bodyA != def->bodyB));
    self->m_type = def->type;
    self->m_prev = NULL;
    self->m_next = NULL;
    self->m_bodyA = def->bodyA;
    self->m_bodyB = def->bodyB;
    self->m_index = 0;
    self->m_collideConnected = def->collideConnected;
    self->m_islandFlag = false;
    self->m_userData = def->userData;
    self->m_edgeA.joint = NULL;
    self->m_edgeA.other = NULL;
    self->m_edgeA.prev = NULL;
    self->m_edgeA.next = NULL;
    self->m_edgeB.joint = NULL;
    self->m_edgeB.other = NULL;
    self->m_edgeB.prev = NULL;
    self->m_edgeB.next = NULL;
    return self;
}
static void b2Joint_dtor(b2Joint *self) {
}
static b2DistanceJointDef *b2DistanceJointDef_ctor(b2DistanceJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_distanceJoint;
    b2Vec2_Set(&self->localAnchorA, 0.0f, 0.0f);
    b2Vec2_Set(&self->localAnchorB, 0.0f, 0.0f);
    self->length = 1.0f;
    self->frequencyHz = 0.0f;
    self->dampingRatio = 0.0f;
    return self;
}
static void b2DistanceJointDef_Initialize(b2DistanceJointDef *self, b2Body *b1, b2Body *b2, b2Vec2 anchor1, b2Vec2 anchor2) {
    ((b2JointDef *)self)->bodyA = b1;
    ((b2JointDef *)self)->bodyB = b2;
    self->localAnchorA = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyA, anchor1);
    self->localAnchorB = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyB, anchor2);
    b2Vec2 d = b2_sub(anchor2, anchor1);
    self->length = b2Vec2_Length(&d);
}
static b2Vec2 b2DistanceJoint_GetAnchorA(b2Joint *self0) {
    b2DistanceJoint *self = (b2DistanceJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
}
static b2Vec2 b2DistanceJoint_GetAnchorB(b2Joint *self0) {
    b2DistanceJoint *self = (b2DistanceJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static b2Vec2 b2DistanceJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2DistanceJoint *self = (b2DistanceJoint *)self0;
    b2Vec2 F = b2_mul((inv_dt * self->m_impulse), self->m_u);
    return F;
}
static float32 b2DistanceJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2DistanceJoint *self = (b2DistanceJoint *)self0;
    ((void)inv_dt);
    return 0.0f;
}
static void b2DistanceJoint_SetLength(b2DistanceJoint *self, float32 length) {
    self->m_length = length;
}
static float32 b2DistanceJoint_GetLength(b2DistanceJoint *self) {
    return self->m_length;
}
static void b2DistanceJoint_SetFrequency(b2DistanceJoint *self, float32 hz) {
    self->m_frequencyHz = hz;
}
static float32 b2DistanceJoint_GetFrequency(b2DistanceJoint *self) {
    return self->m_frequencyHz;
}
static void b2DistanceJoint_SetDampingRatio(b2DistanceJoint *self, float32 ratio) {
    self->m_dampingRatio = ratio;
}
static float32 b2DistanceJoint_GetDampingRatio(b2DistanceJoint *self) {
    return self->m_dampingRatio;
}
static void b2DistanceJoint_Dump(b2Joint *self0) {
    b2DistanceJoint *self = (b2DistanceJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    b2Log("  b2DistanceJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.localAnchorA.Set(%.15lef, %.15lef);\n", self->m_localAnchorA.x, self->m_localAnchorA.y);
    b2Log("  jd.localAnchorB.Set(%.15lef, %.15lef);\n", self->m_localAnchorB.x, self->m_localAnchorB.y);
    b2Log("  jd.length = %.15lef;\n", self->m_length);
    b2Log("  jd.frequencyHz = %.15lef;\n", self->m_frequencyHz);
    b2Log("  jd.dampingRatio = %.15lef;\n", self->m_dampingRatio);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static b2DistanceJoint *b2DistanceJoint_ctor(b2DistanceJoint *self, b2DistanceJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2DistanceJoint_vt;
    self->m_localAnchorA = def->localAnchorA;
    self->m_localAnchorB = def->localAnchorB;
    self->m_length = def->length;
    self->m_frequencyHz = def->frequencyHz;
    self->m_dampingRatio = def->dampingRatio;
    self->m_impulse = 0.0f;
    self->m_gamma = 0.0f;
    self->m_bias = 0.0f;
    return self;
}
static void b2DistanceJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2DistanceJoint *self = (b2DistanceJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    self->m_rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    self->m_rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    self->m_u = b2_sub(b2_sub(b2_add(cB, self->m_rB), cA), self->m_rA);
    float32 length = b2Vec2_Length(&self->m_u);
    if (length > 0.00499999989f) {
        b2Vec2_mulby(&self->m_u, 1.0f / length);
    } else {
        b2Vec2_Set(&self->m_u, 0.0f, 0.0f);
    }
    float32 crAu = b2Cross(self->m_rA, self->m_u);
    float32 crBu = b2Cross(self->m_rB, self->m_u);
    float32 invMass = self->m_invMassA + self->m_invIA * crAu * crAu + self->m_invMassB + self->m_invIB * crBu * crBu;
    self->m_mass = invMass != 0.0f ? 1.0f / invMass : 0.0f;
    if (self->m_frequencyHz > 0.0f) {
        float32 C = length - self->m_length;
        float32 omega = 2.0f * 3.14159274f * self->m_frequencyHz;
        float32 d = 2.0f * self->m_mass * self->m_dampingRatio * omega;
        float32 k = self->m_mass * omega * omega;
        float32 h = data->step.dt;
        self->m_gamma = h * (d + h * k);
        self->m_gamma = self->m_gamma != 0.0f ? 1.0f / self->m_gamma : 0.0f;
        self->m_bias = C * h * k * self->m_gamma;
        invMass += self->m_gamma;
        self->m_mass = invMass != 0.0f ? 1.0f / invMass : 0.0f;
    } else {
        self->m_gamma = 0.0f;
        self->m_bias = 0.0f;
    }
    if (data->step.warmStarting) {
        self->m_impulse *= data->step.dtRatio;
        b2Vec2 P = b2_mul(self->m_impulse, self->m_u);
        b2Vec2_subfrom(&vA, b2_mul(self->m_invMassA, P));
        wA -= self->m_invIA * b2Cross(self->m_rA, P);
        b2Vec2_addto(&vB, b2_mul(self->m_invMassB, P));
        wB += self->m_invIB * b2Cross(self->m_rB, P);
    } else {
        self->m_impulse = 0.0f;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2DistanceJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2DistanceJoint *self = (b2DistanceJoint *)self0;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Vec2 vpA = b2_add(vA, b2Cross_3(wA, self->m_rA));
    b2Vec2 vpB = b2_add(vB, b2Cross_3(wB, self->m_rB));
    float32 Cdot = b2Dot(self->m_u, b2_sub(vpB, vpA));
    float32 impulse = -self->m_mass * (Cdot + self->m_bias + self->m_gamma * self->m_impulse);
    self->m_impulse += impulse;
    b2Vec2 P = b2_mul(impulse, self->m_u);
    b2Vec2_subfrom(&vA, b2_mul(self->m_invMassA, P));
    wA -= self->m_invIA * b2Cross(self->m_rA, P);
    b2Vec2_addto(&vB, b2_mul(self->m_invMassB, P));
    wB += self->m_invIB * b2Cross(self->m_rB, P);
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2DistanceJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2DistanceJoint *self = (b2DistanceJoint *)self0;
    if (self->m_frequencyHz > 0.0f) {
        return true;
    }
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    b2Vec2 u = b2_sub(b2_sub(b2_add(cB, rB), cA), rA);
    float32 length = b2Vec2_Normalize(&u);
    float32 C = length - self->m_length;
    C = b2Clamp(C, -0.200000003f, 0.200000003f);
    float32 impulse = -self->m_mass * C;
    b2Vec2 P = b2_mul(impulse, u);
    b2Vec2_subfrom(&cA, b2_mul(self->m_invMassA, P));
    aA -= self->m_invIA * b2Cross(rA, P);
    b2Vec2_addto(&cB, b2_mul(self->m_invMassB, P));
    aB += self->m_invIB * b2Cross(rB, P);
    data->positions[self->m_indexA].c = cA;
    data->positions[self->m_indexA].a = aA;
    data->positions[self->m_indexB].c = cB;
    data->positions[self->m_indexB].a = aB;
    return b2Abs(C) < 0.00499999989f;
}
static void b2DistanceJoint_dtor(b2Joint *self0) {
    b2DistanceJoint *self = (b2DistanceJoint *)self0;
}
static b2FrictionJointDef *b2FrictionJointDef_ctor(b2FrictionJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_frictionJoint;
    b2Vec2_SetZero(&self->localAnchorA);
    b2Vec2_SetZero(&self->localAnchorB);
    self->maxForce = 0.0f;
    self->maxTorque = 0.0f;
    return self;
}
static void b2FrictionJointDef_Initialize(b2FrictionJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor) {
    ((b2JointDef *)self)->bodyA = bA;
    ((b2JointDef *)self)->bodyB = bB;
    self->localAnchorA = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyA, anchor);
    self->localAnchorB = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyB, anchor);
}
static b2Vec2 b2FrictionJoint_GetAnchorA(b2Joint *self0) {
    b2FrictionJoint *self = (b2FrictionJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
}
static b2Vec2 b2FrictionJoint_GetAnchorB(b2Joint *self0) {
    b2FrictionJoint *self = (b2FrictionJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static b2Vec2 b2FrictionJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2FrictionJoint *self = (b2FrictionJoint *)self0;
    return b2_mul(inv_dt, self->m_linearImpulse);
}
static float32 b2FrictionJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2FrictionJoint *self = (b2FrictionJoint *)self0;
    return inv_dt * self->m_angularImpulse;
}
static void b2FrictionJoint_SetMaxForce(b2FrictionJoint *self, float32 force) {
    b2Assert((b2IsValid(force) && force >= 0.0f));
    self->m_maxForce = force;
}
static float32 b2FrictionJoint_GetMaxForce(b2FrictionJoint *self) {
    return self->m_maxForce;
}
static void b2FrictionJoint_SetMaxTorque(b2FrictionJoint *self, float32 torque) {
    b2Assert((b2IsValid(torque) && torque >= 0.0f));
    self->m_maxTorque = torque;
}
static float32 b2FrictionJoint_GetMaxTorque(b2FrictionJoint *self) {
    return self->m_maxTorque;
}
static void b2FrictionJoint_Dump(b2Joint *self0) {
    b2FrictionJoint *self = (b2FrictionJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    b2Log("  b2FrictionJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.localAnchorA.Set(%.15lef, %.15lef);\n", self->m_localAnchorA.x, self->m_localAnchorA.y);
    b2Log("  jd.localAnchorB.Set(%.15lef, %.15lef);\n", self->m_localAnchorB.x, self->m_localAnchorB.y);
    b2Log("  jd.maxForce = %.15lef;\n", self->m_maxForce);
    b2Log("  jd.maxTorque = %.15lef;\n", self->m_maxTorque);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static b2FrictionJoint *b2FrictionJoint_ctor(b2FrictionJoint *self, b2FrictionJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2FrictionJoint_vt;
    self->m_localAnchorA = def->localAnchorA;
    self->m_localAnchorB = def->localAnchorB;
    b2Vec2_SetZero(&self->m_linearImpulse);
    self->m_angularImpulse = 0.0f;
    self->m_maxForce = def->maxForce;
    self->m_maxTorque = def->maxTorque;
    return self;
}
static void b2FrictionJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2FrictionJoint *self = (b2FrictionJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    self->m_rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    self->m_rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    b2Mat22 K;
    K.ex.x = mA + mB + iA * self->m_rA.y * self->m_rA.y + iB * self->m_rB.y * self->m_rB.y;
    K.ex.y = -iA * self->m_rA.x * self->m_rA.y - iB * self->m_rB.x * self->m_rB.y;
    K.ey.x = K.ex.y;
    K.ey.y = mA + mB + iA * self->m_rA.x * self->m_rA.x + iB * self->m_rB.x * self->m_rB.x;
    self->m_linearMass = b2Mat22_GetInverse(&K);
    self->m_angularMass = iA + iB;
    if (self->m_angularMass > 0.0f) {
        self->m_angularMass = 1.0f / self->m_angularMass;
    }
    if (data->step.warmStarting) {
        b2Vec2_mulby(&self->m_linearImpulse, data->step.dtRatio);
        self->m_angularImpulse *= data->step.dtRatio;
        b2Vec2 P = b2Vec2_make_2(self->m_linearImpulse.x, self->m_linearImpulse.y);
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * (b2Cross(self->m_rA, P) + self->m_angularImpulse);
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * (b2Cross(self->m_rB, P) + self->m_angularImpulse);
    } else {
        b2Vec2_SetZero(&self->m_linearImpulse);
        self->m_angularImpulse = 0.0f;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2FrictionJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2FrictionJoint *self = (b2FrictionJoint *)self0;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    float32 h = data->step.dt;
    {
        float32 Cdot = wB - wA;
        float32 impulse = -self->m_angularMass * Cdot;
        float32 oldImpulse = self->m_angularImpulse;
        float32 maxImpulse = h * self->m_maxTorque;
        self->m_angularImpulse = b2Clamp(self->m_angularImpulse + impulse, -maxImpulse, maxImpulse);
        impulse = self->m_angularImpulse - oldImpulse;
        wA -= iA * impulse;
        wB += iB * impulse;
    }
    {
        b2Vec2 Cdot = b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, self->m_rB)), vA), b2Cross_3(wA, self->m_rA));
        b2Vec2 impulse = b2Vec2_neg((b2Vec2[1]){b2Mul(self->m_linearMass, Cdot)});
        b2Vec2 oldImpulse = self->m_linearImpulse;
        b2Vec2_addto(&self->m_linearImpulse, impulse);
        float32 maxImpulse = h * self->m_maxForce;
        if (b2Vec2_LengthSquared(&self->m_linearImpulse) > maxImpulse * maxImpulse) {
            b2Vec2_Normalize(&self->m_linearImpulse);
            b2Vec2_mulby(&self->m_linearImpulse, maxImpulse);
        }
        impulse = b2_sub(self->m_linearImpulse, oldImpulse);
        b2Vec2_subfrom(&vA, b2_mul(mA, impulse));
        wA -= iA * b2Cross(self->m_rA, impulse);
        b2Vec2_addto(&vB, b2_mul(mB, impulse));
        wB += iB * b2Cross(self->m_rB, impulse);
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2FrictionJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2FrictionJoint *self = (b2FrictionJoint *)self0;
    ((void)((*data)));
    return true;
}
static void b2FrictionJoint_dtor(b2Joint *self0) {
    b2FrictionJoint *self = (b2FrictionJoint *)self0;
}
static b2GearJointDef *b2GearJointDef_ctor(b2GearJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_gearJoint;
    self->joint1 = NULL;
    self->joint2 = NULL;
    self->ratio = 1.0f;
    return self;
}
static b2Vec2 b2GearJoint_GetAnchorA(b2Joint *self0) {
    b2GearJoint *self = (b2GearJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
}
static b2Vec2 b2GearJoint_GetAnchorB(b2Joint *self0) {
    b2GearJoint *self = (b2GearJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static b2Vec2 b2GearJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2GearJoint *self = (b2GearJoint *)self0;
    b2Vec2 P = b2_mul(self->m_impulse, self->m_JvAC);
    return b2_mul(inv_dt, P);
}
static float32 b2GearJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2GearJoint *self = (b2GearJoint *)self0;
    float32 L = self->m_impulse * self->m_JwA;
    return inv_dt * L;
}
static b2Joint *b2GearJoint_GetJoint1(b2GearJoint *self) {
    return self->m_joint1;
}
static b2Joint *b2GearJoint_GetJoint2(b2GearJoint *self) {
    return self->m_joint2;
}
static void b2GearJoint_SetRatio(b2GearJoint *self, float32 ratio) {
    b2Assert((b2IsValid(ratio)));
    self->m_ratio = ratio;
}
static float32 b2GearJoint_GetRatio(b2GearJoint *self) {
    return self->m_ratio;
}
static void b2GearJoint_Dump(b2Joint *self0) {
    b2GearJoint *self = (b2GearJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    int32 index1 = self->m_joint1->m_index;
    int32 index2 = self->m_joint2->m_index;
    b2Log("  b2GearJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.joint1 = joints[%d];\n", index1);
    b2Log("  jd.joint2 = joints[%d];\n", index2);
    b2Log("  jd.ratio = %.15lef;\n", self->m_ratio);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static b2GearJoint *b2GearJoint_ctor(b2GearJoint *self, b2GearJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2GearJoint_vt;
    self->m_joint1 = def->joint1;
    self->m_joint2 = def->joint2;
    self->m_typeA = b2Joint_GetType(self->m_joint1);
    self->m_typeB = b2Joint_GetType(self->m_joint2);
    b2Assert((self->m_typeA == e_revoluteJoint || self->m_typeA == e_prismaticJoint));
    b2Assert((self->m_typeB == e_revoluteJoint || self->m_typeB == e_prismaticJoint));
    float32 coordinateA;
    float32 coordinateB;
    self->m_bodyC = b2Joint_GetBodyA(self->m_joint1);
    ((b2Joint *)self)->m_bodyA = b2Joint_GetBodyB(self->m_joint1);
    b2Transform xfA = (((b2Joint *)self)->m_bodyA)->m_xf;
    float32 aA = (((b2Joint *)self)->m_bodyA)->m_sweep.a;
    b2Transform xfC = self->m_bodyC->m_xf;
    float32 aC = self->m_bodyC->m_sweep.a;
    if (self->m_typeA == e_revoluteJoint) {
        b2RevoluteJoint *revolute = ((b2RevoluteJoint *)(def->joint1));
        self->m_localAnchorC = revolute->m_localAnchorA;
        self->m_localAnchorA = revolute->m_localAnchorB;
        self->m_referenceAngleA = revolute->m_referenceAngle;
        b2Vec2_SetZero(&self->m_localAxisC);
        coordinateA = aA - aC - self->m_referenceAngleA;
    } else {
        b2PrismaticJoint *prismatic = ((b2PrismaticJoint *)(def->joint1));
        self->m_localAnchorC = prismatic->m_localAnchorA;
        self->m_localAnchorA = prismatic->m_localAnchorB;
        self->m_referenceAngleA = prismatic->m_referenceAngle;
        self->m_localAxisC = prismatic->m_localXAxisA;
        b2Vec2 pC = self->m_localAnchorC;
        b2Vec2 pA = b2MulT_4(xfC.q, b2_add(b2Mul_5(xfA.q, self->m_localAnchorA), (b2_sub(xfA.p, xfC.p))));
        coordinateA = b2Dot(b2_sub(pA, pC), self->m_localAxisC);
    }
    self->m_bodyD = b2Joint_GetBodyA(self->m_joint2);
    ((b2Joint *)self)->m_bodyB = b2Joint_GetBodyB(self->m_joint2);
    b2Transform xfB = (((b2Joint *)self)->m_bodyB)->m_xf;
    float32 aB = (((b2Joint *)self)->m_bodyB)->m_sweep.a;
    b2Transform xfD = self->m_bodyD->m_xf;
    float32 aD = self->m_bodyD->m_sweep.a;
    if (self->m_typeB == e_revoluteJoint) {
        b2RevoluteJoint *revolute = ((b2RevoluteJoint *)(def->joint2));
        self->m_localAnchorD = revolute->m_localAnchorA;
        self->m_localAnchorB = revolute->m_localAnchorB;
        self->m_referenceAngleB = revolute->m_referenceAngle;
        b2Vec2_SetZero(&self->m_localAxisD);
        coordinateB = aB - aD - self->m_referenceAngleB;
    } else {
        b2PrismaticJoint *prismatic = ((b2PrismaticJoint *)(def->joint2));
        self->m_localAnchorD = prismatic->m_localAnchorA;
        self->m_localAnchorB = prismatic->m_localAnchorB;
        self->m_referenceAngleB = prismatic->m_referenceAngle;
        self->m_localAxisD = prismatic->m_localXAxisA;
        b2Vec2 pD = self->m_localAnchorD;
        b2Vec2 pB = b2MulT_4(xfD.q, b2_add(b2Mul_5(xfB.q, self->m_localAnchorB), (b2_sub(xfB.p, xfD.p))));
        coordinateB = b2Dot(b2_sub(pB, pD), self->m_localAxisD);
    }
    self->m_ratio = def->ratio;
    self->m_constant = coordinateA + self->m_ratio * coordinateB;
    self->m_impulse = 0.0f;
    return self;
}
static void b2GearJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2GearJoint *self = (b2GearJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_indexC = self->m_bodyC->m_islandIndex;
    self->m_indexD = self->m_bodyD->m_islandIndex;
    self->m_lcA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_lcB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_lcC = self->m_bodyC->m_sweep.localCenter;
    self->m_lcD = self->m_bodyD->m_sweep.localCenter;
    self->m_mA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_mB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_mC = self->m_bodyC->m_invMass;
    self->m_mD = self->m_bodyD->m_invMass;
    self->m_iA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_iB = (((b2Joint *)self)->m_bodyB)->m_invI;
    self->m_iC = self->m_bodyC->m_invI;
    self->m_iD = self->m_bodyD->m_invI;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    float32 aC = data->positions[self->m_indexC].a;
    b2Vec2 vC = data->velocities[self->m_indexC].v;
    float32 wC = data->velocities[self->m_indexC].w;
    float32 aD = data->positions[self->m_indexD].a;
    b2Vec2 vD = data->velocities[self->m_indexD].v;
    float32 wD = data->velocities[self->m_indexD].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    b2Rot qC = b2Rot_make_2(aC);
    b2Rot qD = b2Rot_make_2(aD);
    self->m_mass = 0.0f;
    if (self->m_typeA == e_revoluteJoint) {
        b2Vec2_SetZero(&self->m_JvAC);
        self->m_JwA = 1.0f;
        self->m_JwC = 1.0f;
        self->m_mass += self->m_iA + self->m_iC;
    } else {
        b2Vec2 u = b2Mul_5(qC, self->m_localAxisC);
        b2Vec2 rC = b2Mul_5(qC, b2_sub(self->m_localAnchorC, self->m_lcC));
        b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_lcA));
        self->m_JvAC = u;
        self->m_JwC = b2Cross(rC, u);
        self->m_JwA = b2Cross(rA, u);
        self->m_mass += self->m_mC + self->m_mA + self->m_iC * self->m_JwC * self->m_JwC + self->m_iA * self->m_JwA * self->m_JwA;
    }
    if (self->m_typeB == e_revoluteJoint) {
        b2Vec2_SetZero(&self->m_JvBD);
        self->m_JwB = self->m_ratio;
        self->m_JwD = self->m_ratio;
        self->m_mass += self->m_ratio * self->m_ratio * (self->m_iB + self->m_iD);
    } else {
        b2Vec2 u = b2Mul_5(qD, self->m_localAxisD);
        b2Vec2 rD = b2Mul_5(qD, b2_sub(self->m_localAnchorD, self->m_lcD));
        b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_lcB));
        self->m_JvBD = b2_mul(self->m_ratio, u);
        self->m_JwD = self->m_ratio * b2Cross(rD, u);
        self->m_JwB = self->m_ratio * b2Cross(rB, u);
        self->m_mass += self->m_ratio * self->m_ratio * (self->m_mD + self->m_mB) + self->m_iD * self->m_JwD * self->m_JwD + self->m_iB * self->m_JwB * self->m_JwB;
    }
    self->m_mass = self->m_mass > 0.0f ? 1.0f / self->m_mass : 0.0f;
    if (data->step.warmStarting) {
        b2Vec2_addto(&vA, b2_mul((self->m_mA * self->m_impulse), self->m_JvAC));
        wA += self->m_iA * self->m_impulse * self->m_JwA;
        b2Vec2_addto(&vB, b2_mul((self->m_mB * self->m_impulse), self->m_JvBD));
        wB += self->m_iB * self->m_impulse * self->m_JwB;
        b2Vec2_subfrom(&vC, b2_mul((self->m_mC * self->m_impulse), self->m_JvAC));
        wC -= self->m_iC * self->m_impulse * self->m_JwC;
        b2Vec2_subfrom(&vD, b2_mul((self->m_mD * self->m_impulse), self->m_JvBD));
        wD -= self->m_iD * self->m_impulse * self->m_JwD;
    } else {
        self->m_impulse = 0.0f;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
    data->velocities[self->m_indexC].v = vC;
    data->velocities[self->m_indexC].w = wC;
    data->velocities[self->m_indexD].v = vD;
    data->velocities[self->m_indexD].w = wD;
}
static void b2GearJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2GearJoint *self = (b2GearJoint *)self0;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Vec2 vC = data->velocities[self->m_indexC].v;
    float32 wC = data->velocities[self->m_indexC].w;
    b2Vec2 vD = data->velocities[self->m_indexD].v;
    float32 wD = data->velocities[self->m_indexD].w;
    float32 Cdot = b2Dot(self->m_JvAC, b2_sub(vA, vC)) + b2Dot(self->m_JvBD, b2_sub(vB, vD));
    Cdot += (self->m_JwA * wA - self->m_JwC * wC) + (self->m_JwB * wB - self->m_JwD * wD);
    float32 impulse = -self->m_mass * Cdot;
    self->m_impulse += impulse;
    b2Vec2_addto(&vA, b2_mul((self->m_mA * impulse), self->m_JvAC));
    wA += self->m_iA * impulse * self->m_JwA;
    b2Vec2_addto(&vB, b2_mul((self->m_mB * impulse), self->m_JvBD));
    wB += self->m_iB * impulse * self->m_JwB;
    b2Vec2_subfrom(&vC, b2_mul((self->m_mC * impulse), self->m_JvAC));
    wC -= self->m_iC * impulse * self->m_JwC;
    b2Vec2_subfrom(&vD, b2_mul((self->m_mD * impulse), self->m_JvBD));
    wD -= self->m_iD * impulse * self->m_JwD;
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
    data->velocities[self->m_indexC].v = vC;
    data->velocities[self->m_indexC].w = wC;
    data->velocities[self->m_indexD].v = vD;
    data->velocities[self->m_indexD].w = wD;
}
static bool b2GearJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2GearJoint *self = (b2GearJoint *)self0;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 cC = data->positions[self->m_indexC].c;
    float32 aC = data->positions[self->m_indexC].a;
    b2Vec2 cD = data->positions[self->m_indexD].c;
    float32 aD = data->positions[self->m_indexD].a;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    b2Rot qC = b2Rot_make_2(aC);
    b2Rot qD = b2Rot_make_2(aD);
    float32 linearError = 0.0f;
    float32 coordinateA;
    float32 coordinateB;
    b2Vec2 JvAC;
    b2Vec2 JvBD;
    float32 JwA;
    float32 JwB;
    float32 JwC;
    float32 JwD;
    float32 mass = 0.0f;
    if (self->m_typeA == e_revoluteJoint) {
        b2Vec2_SetZero(&JvAC);
        JwA = 1.0f;
        JwC = 1.0f;
        mass += self->m_iA + self->m_iC;
        coordinateA = aA - aC - self->m_referenceAngleA;
    } else {
        b2Vec2 u = b2Mul_5(qC, self->m_localAxisC);
        b2Vec2 rC = b2Mul_5(qC, b2_sub(self->m_localAnchorC, self->m_lcC));
        b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_lcA));
        JvAC = u;
        JwC = b2Cross(rC, u);
        JwA = b2Cross(rA, u);
        mass += self->m_mC + self->m_mA + self->m_iC * JwC * JwC + self->m_iA * JwA * JwA;
        b2Vec2 pC = b2_sub(self->m_localAnchorC, self->m_lcC);
        b2Vec2 pA = b2MulT_4(qC, b2_add(rA, (b2_sub(cA, cC))));
        coordinateA = b2Dot(b2_sub(pA, pC), self->m_localAxisC);
    }
    if (self->m_typeB == e_revoluteJoint) {
        b2Vec2_SetZero(&JvBD);
        JwB = self->m_ratio;
        JwD = self->m_ratio;
        mass += self->m_ratio * self->m_ratio * (self->m_iB + self->m_iD);
        coordinateB = aB - aD - self->m_referenceAngleB;
    } else {
        b2Vec2 u = b2Mul_5(qD, self->m_localAxisD);
        b2Vec2 rD = b2Mul_5(qD, b2_sub(self->m_localAnchorD, self->m_lcD));
        b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_lcB));
        JvBD = b2_mul(self->m_ratio, u);
        JwD = self->m_ratio * b2Cross(rD, u);
        JwB = self->m_ratio * b2Cross(rB, u);
        mass += self->m_ratio * self->m_ratio * (self->m_mD + self->m_mB) + self->m_iD * JwD * JwD + self->m_iB * JwB * JwB;
        b2Vec2 pD = b2_sub(self->m_localAnchorD, self->m_lcD);
        b2Vec2 pB = b2MulT_4(qD, b2_add(rB, (b2_sub(cB, cD))));
        coordinateB = b2Dot(b2_sub(pB, pD), self->m_localAxisD);
    }
    float32 C = (coordinateA + self->m_ratio * coordinateB) - self->m_constant;
    float32 impulse = 0.0f;
    if (mass > 0.0f) {
        impulse = -C / mass;
    }
    b2Vec2_addto(&cA, b2_mul(self->m_mA * impulse, JvAC));
    aA += self->m_iA * impulse * JwA;
    b2Vec2_addto(&cB, b2_mul(self->m_mB * impulse, JvBD));
    aB += self->m_iB * impulse * JwB;
    b2Vec2_subfrom(&cC, b2_mul(self->m_mC * impulse, JvAC));
    aC -= self->m_iC * impulse * JwC;
    b2Vec2_subfrom(&cD, b2_mul(self->m_mD * impulse, JvBD));
    aD -= self->m_iD * impulse * JwD;
    data->positions[self->m_indexA].c = cA;
    data->positions[self->m_indexA].a = aA;
    data->positions[self->m_indexB].c = cB;
    data->positions[self->m_indexB].a = aB;
    data->positions[self->m_indexC].c = cC;
    data->positions[self->m_indexC].a = aC;
    data->positions[self->m_indexD].c = cD;
    data->positions[self->m_indexD].a = aD;
    return linearError < 0.00499999989f;
}
static void b2GearJoint_dtor(b2Joint *self0) {
    b2GearJoint *self = (b2GearJoint *)self0;
}
static b2RevoluteJointDef *b2RevoluteJointDef_ctor(b2RevoluteJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_revoluteJoint;
    b2Vec2_Set(&self->localAnchorA, 0.0f, 0.0f);
    b2Vec2_Set(&self->localAnchorB, 0.0f, 0.0f);
    self->referenceAngle = 0.0f;
    self->lowerAngle = 0.0f;
    self->upperAngle = 0.0f;
    self->maxMotorTorque = 0.0f;
    self->motorSpeed = 0.0f;
    self->enableLimit = false;
    self->enableMotor = false;
    return self;
}
static void b2RevoluteJointDef_Initialize(b2RevoluteJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor) {
    ((b2JointDef *)self)->bodyA = bA;
    ((b2JointDef *)self)->bodyB = bB;
    self->localAnchorA = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyA, anchor);
    self->localAnchorB = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyB, anchor);
    self->referenceAngle = b2Body_GetAngle(((b2JointDef *)self)->bodyB) - b2Body_GetAngle(((b2JointDef *)self)->bodyA);
}
static b2Vec2 b2RevoluteJoint_GetAnchorA(b2Joint *self0) {
    b2RevoluteJoint *self = (b2RevoluteJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
}
static b2Vec2 b2RevoluteJoint_GetAnchorB(b2Joint *self0) {
    b2RevoluteJoint *self = (b2RevoluteJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static float32 b2RevoluteJoint_GetReferenceAngle(b2RevoluteJoint *self) {
    return self->m_referenceAngle;
}
static float32 b2RevoluteJoint_GetJointAngle(b2RevoluteJoint *self) {
    b2Body *bA = ((b2Joint *)self)->m_bodyA;
    b2Body *bB = ((b2Joint *)self)->m_bodyB;
    return bB->m_sweep.a - bA->m_sweep.a - self->m_referenceAngle;
}
static float32 b2RevoluteJoint_GetJointSpeed(b2RevoluteJoint *self) {
    b2Body *bA = ((b2Joint *)self)->m_bodyA;
    b2Body *bB = ((b2Joint *)self)->m_bodyB;
    return bB->m_angularVelocity - bA->m_angularVelocity;
}
static bool b2RevoluteJoint_IsLimitEnabled(b2RevoluteJoint *self) {
    return self->m_enableLimit;
}
static void b2RevoluteJoint_EnableLimit(b2RevoluteJoint *self, bool flag) {
    if (flag != self->m_enableLimit) {
        b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
        b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
        self->m_enableLimit = flag;
        self->m_impulse.z = 0.0f;
    }
}
static float32 b2RevoluteJoint_GetLowerLimit(b2RevoluteJoint *self) {
    return self->m_lowerAngle;
}
static float32 b2RevoluteJoint_GetUpperLimit(b2RevoluteJoint *self) {
    return self->m_upperAngle;
}
static void b2RevoluteJoint_SetLimits(b2RevoluteJoint *self, float32 lower, float32 upper) {
    b2Assert((lower <= upper));
    if (lower != self->m_lowerAngle || upper != self->m_upperAngle) {
        b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
        b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
        self->m_impulse.z = 0.0f;
        self->m_lowerAngle = lower;
        self->m_upperAngle = upper;
    }
}
static bool b2RevoluteJoint_IsMotorEnabled(b2RevoluteJoint *self) {
    return self->m_enableMotor;
}
static void b2RevoluteJoint_EnableMotor(b2RevoluteJoint *self, bool flag) {
    b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
    b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    self->m_enableMotor = flag;
}
static void b2RevoluteJoint_SetMotorSpeed(b2RevoluteJoint *self, float32 speed) {
    b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
    b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    self->m_motorSpeed = speed;
}
static float32 b2RevoluteJoint_GetMotorSpeed(b2RevoluteJoint *self) {
    return self->m_motorSpeed;
}
static void b2RevoluteJoint_SetMaxMotorTorque(b2RevoluteJoint *self, float32 torque) {
    b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
    b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    self->m_maxMotorTorque = torque;
}
static float32 b2RevoluteJoint_GetMaxMotorTorque(b2RevoluteJoint *self) {
    return self->m_maxMotorTorque;
}
static b2Vec2 b2RevoluteJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2RevoluteJoint *self = (b2RevoluteJoint *)self0;
    b2Vec2 P = b2Vec2_make_2(self->m_impulse.x, self->m_impulse.y);
    return b2_mul(inv_dt, P);
}
static float32 b2RevoluteJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2RevoluteJoint *self = (b2RevoluteJoint *)self0;
    return inv_dt * self->m_impulse.z;
}
static float32 b2RevoluteJoint_GetMotorTorque(b2RevoluteJoint *self, float32 inv_dt) {
    return inv_dt * self->m_motorImpulse;
}
static void b2RevoluteJoint_Dump(b2Joint *self0) {
    b2RevoluteJoint *self = (b2RevoluteJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    b2Log("  b2RevoluteJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.localAnchorA.Set(%.15lef, %.15lef);\n", self->m_localAnchorA.x, self->m_localAnchorA.y);
    b2Log("  jd.localAnchorB.Set(%.15lef, %.15lef);\n", self->m_localAnchorB.x, self->m_localAnchorB.y);
    b2Log("  jd.referenceAngle = %.15lef;\n", self->m_referenceAngle);
    b2Log("  jd.enableLimit = bool(%d);\n", self->m_enableLimit);
    b2Log("  jd.lowerAngle = %.15lef;\n", self->m_lowerAngle);
    b2Log("  jd.upperAngle = %.15lef;\n", self->m_upperAngle);
    b2Log("  jd.enableMotor = bool(%d);\n", self->m_enableMotor);
    b2Log("  jd.motorSpeed = %.15lef;\n", self->m_motorSpeed);
    b2Log("  jd.maxMotorTorque = %.15lef;\n", self->m_maxMotorTorque);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static b2RevoluteJoint *b2RevoluteJoint_ctor(b2RevoluteJoint *self, b2RevoluteJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2RevoluteJoint_vt;
    self->m_localAnchorA = def->localAnchorA;
    self->m_localAnchorB = def->localAnchorB;
    self->m_referenceAngle = def->referenceAngle;
    b2Vec3_SetZero(&self->m_impulse);
    self->m_motorImpulse = 0.0f;
    self->m_lowerAngle = def->lowerAngle;
    self->m_upperAngle = def->upperAngle;
    self->m_maxMotorTorque = def->maxMotorTorque;
    self->m_motorSpeed = def->motorSpeed;
    self->m_enableLimit = def->enableLimit;
    self->m_enableMotor = def->enableMotor;
    self->m_limitState = e_inactiveLimit;
    return self;
}
static void b2RevoluteJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2RevoluteJoint *self = (b2RevoluteJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    self->m_rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    self->m_rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    bool fixedRotation = (iA + iB == 0.0f);
    self->m_mass.ex.x = mA + mB + self->m_rA.y * self->m_rA.y * iA + self->m_rB.y * self->m_rB.y * iB;
    self->m_mass.ey.x = -self->m_rA.y * self->m_rA.x * iA - self->m_rB.y * self->m_rB.x * iB;
    self->m_mass.ez.x = -self->m_rA.y * iA - self->m_rB.y * iB;
    self->m_mass.ex.y = self->m_mass.ey.x;
    self->m_mass.ey.y = mA + mB + self->m_rA.x * self->m_rA.x * iA + self->m_rB.x * self->m_rB.x * iB;
    self->m_mass.ez.y = self->m_rA.x * iA + self->m_rB.x * iB;
    self->m_mass.ex.z = self->m_mass.ez.x;
    self->m_mass.ey.z = self->m_mass.ez.y;
    self->m_mass.ez.z = iA + iB;
    self->m_motorMass = iA + iB;
    if (self->m_motorMass > 0.0f) {
        self->m_motorMass = 1.0f / self->m_motorMass;
    }
    if (self->m_enableMotor == false || fixedRotation) {
        self->m_motorImpulse = 0.0f;
    }
    if (self->m_enableLimit && fixedRotation == false) {
        float32 jointAngle = aB - aA - self->m_referenceAngle;
        if (b2Abs(self->m_upperAngle - self->m_lowerAngle) < 2.0f * (2.0f / 180.0f * 3.14159274f)) {
            self->m_limitState = e_equalLimits;
        } else if (jointAngle <= self->m_lowerAngle) {
            if (self->m_limitState != e_atLowerLimit) {
                self->m_impulse.z = 0.0f;
            }
            self->m_limitState = e_atLowerLimit;
        } else if (jointAngle >= self->m_upperAngle) {
            if (self->m_limitState != e_atUpperLimit) {
                self->m_impulse.z = 0.0f;
            }
            self->m_limitState = e_atUpperLimit;
        } else {
            self->m_limitState = e_inactiveLimit;
            self->m_impulse.z = 0.0f;
        }
    } else {
        self->m_limitState = e_inactiveLimit;
    }
    if (data->step.warmStarting) {
        b2Vec3_mulby(&self->m_impulse, data->step.dtRatio);
        self->m_motorImpulse *= data->step.dtRatio;
        b2Vec2 P = b2Vec2_make_2(self->m_impulse.x, self->m_impulse.y);
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * (b2Cross(self->m_rA, P) + self->m_motorImpulse + self->m_impulse.z);
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * (b2Cross(self->m_rB, P) + self->m_motorImpulse + self->m_impulse.z);
    } else {
        b2Vec3_SetZero(&self->m_impulse);
        self->m_motorImpulse = 0.0f;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2RevoluteJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2RevoluteJoint *self = (b2RevoluteJoint *)self0;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    bool fixedRotation = (iA + iB == 0.0f);
    if (self->m_enableMotor && self->m_limitState != e_equalLimits && fixedRotation == false) {
        float32 Cdot = wB - wA - self->m_motorSpeed;
        float32 impulse = -self->m_motorMass * Cdot;
        float32 oldImpulse = self->m_motorImpulse;
        float32 maxImpulse = data->step.dt * self->m_maxMotorTorque;
        self->m_motorImpulse = b2Clamp(self->m_motorImpulse + impulse, -maxImpulse, maxImpulse);
        impulse = self->m_motorImpulse - oldImpulse;
        wA -= iA * impulse;
        wB += iB * impulse;
    }
    if (self->m_enableLimit && self->m_limitState != e_inactiveLimit && fixedRotation == false) {
        b2Vec2 Cdot1 = b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, self->m_rB)), vA), b2Cross_3(wA, self->m_rA));
        float32 Cdot2 = wB - wA;
        b2Vec3 Cdot = b2Vec3_make_2(Cdot1.x, Cdot1.y, Cdot2);
        b2Vec3 impulse = b2Vec3_neg((b2Vec3[1]){b2Mat33_Solve33(&self->m_mass, Cdot)});
        if (self->m_limitState == e_equalLimits) {
            b2Vec3_addto(&self->m_impulse, impulse);
        } else if (self->m_limitState == e_atLowerLimit) {
            float32 newImpulse = self->m_impulse.z + impulse.z;
            if (newImpulse < 0.0f) {
                b2Vec2 rhs = b2_add(b2Vec2_neg(&Cdot1), b2_mul(self->m_impulse.z, b2Vec2_make_2(self->m_mass.ez.x, self->m_mass.ez.y)));
                b2Vec2 reduced = b2Mat33_Solve22(&self->m_mass, rhs);
                impulse.x = reduced.x;
                impulse.y = reduced.y;
                impulse.z = -self->m_impulse.z;
                self->m_impulse.x += reduced.x;
                self->m_impulse.y += reduced.y;
                self->m_impulse.z = 0.0f;
            } else {
                b2Vec3_addto(&self->m_impulse, impulse);
            }
        } else if (self->m_limitState == e_atUpperLimit) {
            float32 newImpulse = self->m_impulse.z + impulse.z;
            if (newImpulse > 0.0f) {
                b2Vec2 rhs = b2_add(b2Vec2_neg(&Cdot1), b2_mul(self->m_impulse.z, b2Vec2_make_2(self->m_mass.ez.x, self->m_mass.ez.y)));
                b2Vec2 reduced = b2Mat33_Solve22(&self->m_mass, rhs);
                impulse.x = reduced.x;
                impulse.y = reduced.y;
                impulse.z = -self->m_impulse.z;
                self->m_impulse.x += reduced.x;
                self->m_impulse.y += reduced.y;
                self->m_impulse.z = 0.0f;
            } else {
                b2Vec3_addto(&self->m_impulse, impulse);
            }
        }
        b2Vec2 P = b2Vec2_make_2(impulse.x, impulse.y);
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * (b2Cross(self->m_rA, P) + impulse.z);
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * (b2Cross(self->m_rB, P) + impulse.z);
    } else {
        b2Vec2 Cdot = b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, self->m_rB)), vA), b2Cross_3(wA, self->m_rA));
        b2Vec2 impulse = b2Mat33_Solve22(&self->m_mass, b2Vec2_neg(&Cdot));
        self->m_impulse.x += impulse.x;
        self->m_impulse.y += impulse.y;
        b2Vec2_subfrom(&vA, b2_mul(mA, impulse));
        wA -= iA * b2Cross(self->m_rA, impulse);
        b2Vec2_addto(&vB, b2_mul(mB, impulse));
        wB += iB * b2Cross(self->m_rB, impulse);
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2RevoluteJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2RevoluteJoint *self = (b2RevoluteJoint *)self0;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    float32 angularError = 0.0f;
    float32 positionError = 0.0f;
    bool fixedRotation = (self->m_invIA + self->m_invIB == 0.0f);
    if (self->m_enableLimit && self->m_limitState != e_inactiveLimit && fixedRotation == false) {
        float32 angle = aB - aA - self->m_referenceAngle;
        float32 limitImpulse = 0.0f;
        if (self->m_limitState == e_equalLimits) {
            float32 C = b2Clamp(angle - self->m_lowerAngle, -(8.0f / 180.0f * 3.14159274f), (8.0f / 180.0f * 3.14159274f));
            limitImpulse = -self->m_motorMass * C;
            angularError = b2Abs(C);
        } else if (self->m_limitState == e_atLowerLimit) {
            float32 C = angle - self->m_lowerAngle;
            angularError = -C;
            C = b2Clamp(C + (2.0f / 180.0f * 3.14159274f), -(8.0f / 180.0f * 3.14159274f), 0.0f);
            limitImpulse = -self->m_motorMass * C;
        } else if (self->m_limitState == e_atUpperLimit) {
            float32 C = angle - self->m_upperAngle;
            angularError = C;
            C = b2Clamp(C - (2.0f / 180.0f * 3.14159274f), 0.0f, (8.0f / 180.0f * 3.14159274f));
            limitImpulse = -self->m_motorMass * C;
        }
        aA -= self->m_invIA * limitImpulse;
        aB += self->m_invIB * limitImpulse;
    }
    {
        b2Rot_Set(&qA, aA);
        b2Rot_Set(&qB, aB);
        b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
        b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
        b2Vec2 C = b2_sub(b2_sub(b2_add(cB, rB), cA), rA);
        positionError = b2Vec2_Length(&C);
        float32 mA = self->m_invMassA;
        float32 mB = self->m_invMassB;
        float32 iA = self->m_invIA;
        float32 iB = self->m_invIB;
        b2Mat22 K;
        K.ex.x = mA + mB + iA * rA.y * rA.y + iB * rB.y * rB.y;
        K.ex.y = -iA * rA.x * rA.y - iB * rB.x * rB.y;
        K.ey.x = K.ex.y;
        K.ey.y = mA + mB + iA * rA.x * rA.x + iB * rB.x * rB.x;
        b2Vec2 impulse = b2Vec2_neg((b2Vec2[1]){b2Mat22_Solve(&K, C)});
        b2Vec2_subfrom(&cA, b2_mul(mA, impulse));
        aA -= iA * b2Cross(rA, impulse);
        b2Vec2_addto(&cB, b2_mul(mB, impulse));
        aB += iB * b2Cross(rB, impulse);
    }
    data->positions[self->m_indexA].c = cA;
    data->positions[self->m_indexA].a = aA;
    data->positions[self->m_indexB].c = cB;
    data->positions[self->m_indexB].a = aB;
    return positionError <= 0.00499999989f && angularError <= (2.0f / 180.0f * 3.14159274f);
}
static void b2RevoluteJoint_dtor(b2Joint *self0) {
    b2RevoluteJoint *self = (b2RevoluteJoint *)self0;
}
static b2PrismaticJointDef *b2PrismaticJointDef_ctor(b2PrismaticJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_prismaticJoint;
    b2Vec2_SetZero(&self->localAnchorA);
    b2Vec2_SetZero(&self->localAnchorB);
    b2Vec2_Set(&self->localAxisA, 1.0f, 0.0f);
    self->referenceAngle = 0.0f;
    self->enableLimit = false;
    self->lowerTranslation = 0.0f;
    self->upperTranslation = 0.0f;
    self->enableMotor = false;
    self->maxMotorForce = 0.0f;
    self->motorSpeed = 0.0f;
    return self;
}
static void b2PrismaticJointDef_Initialize(b2PrismaticJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor, b2Vec2 axis) {
    ((b2JointDef *)self)->bodyA = bA;
    ((b2JointDef *)self)->bodyB = bB;
    self->localAnchorA = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyA, anchor);
    self->localAnchorB = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyB, anchor);
    self->localAxisA = b2Body_GetLocalVector(((b2JointDef *)self)->bodyA, axis);
    self->referenceAngle = b2Body_GetAngle(((b2JointDef *)self)->bodyB) - b2Body_GetAngle(((b2JointDef *)self)->bodyA);
}
static b2Vec2 b2PrismaticJoint_GetAnchorA(b2Joint *self0) {
    b2PrismaticJoint *self = (b2PrismaticJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
}
static b2Vec2 b2PrismaticJoint_GetAnchorB(b2Joint *self0) {
    b2PrismaticJoint *self = (b2PrismaticJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static b2Vec2 b2PrismaticJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2PrismaticJoint *self = (b2PrismaticJoint *)self0;
    return b2_mul(inv_dt, (b2_add(b2_mul(self->m_impulse.x, self->m_perp), b2_mul((self->m_motorImpulse + self->m_impulse.z), self->m_axis))));
}
static float32 b2PrismaticJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2PrismaticJoint *self = (b2PrismaticJoint *)self0;
    return inv_dt * self->m_impulse.y;
}
static b2Vec2 b2PrismaticJoint_GetLocalAxisA(b2PrismaticJoint *self) {
    return self->m_localXAxisA;
}
static float32 b2PrismaticJoint_GetReferenceAngle(b2PrismaticJoint *self) {
    return self->m_referenceAngle;
}
static float32 b2PrismaticJoint_GetJointTranslation(b2PrismaticJoint *self) {
    b2Vec2 pA = b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
    b2Vec2 pB = b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
    b2Vec2 d = b2_sub(pB, pA);
    b2Vec2 axis = b2Body_GetWorldVector(((b2Joint *)self)->m_bodyA, self->m_localXAxisA);
    float32 translation = b2Dot(d, axis);
    return translation;
}
static float32 b2PrismaticJoint_GetJointSpeed(b2PrismaticJoint *self) {
    b2Body *bA = ((b2Joint *)self)->m_bodyA;
    b2Body *bB = ((b2Joint *)self)->m_bodyB;
    b2Vec2 rA = b2Mul_5(bA->m_xf.q, b2_sub(self->m_localAnchorA, bA->m_sweep.localCenter));
    b2Vec2 rB = b2Mul_5(bB->m_xf.q, b2_sub(self->m_localAnchorB, bB->m_sweep.localCenter));
    b2Vec2 p1 = b2_add(bA->m_sweep.c, rA);
    b2Vec2 p2 = b2_add(bB->m_sweep.c, rB);
    b2Vec2 d = b2_sub(p2, p1);
    b2Vec2 axis = b2Mul_5(bA->m_xf.q, self->m_localXAxisA);
    b2Vec2 vA = bA->m_linearVelocity;
    b2Vec2 vB = bB->m_linearVelocity;
    float32 wA = bA->m_angularVelocity;
    float32 wB = bB->m_angularVelocity;
    float32 speed = b2Dot(d, b2Cross_3(wA, axis)) + b2Dot(axis, b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, rB)), vA), b2Cross_3(wA, rA)));
    return speed;
}
static bool b2PrismaticJoint_IsLimitEnabled(b2PrismaticJoint *self) {
    return self->m_enableLimit;
}
static void b2PrismaticJoint_EnableLimit(b2PrismaticJoint *self, bool flag) {
    if (flag != self->m_enableLimit) {
        b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
        b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
        self->m_enableLimit = flag;
        self->m_impulse.z = 0.0f;
    }
}
static float32 b2PrismaticJoint_GetLowerLimit(b2PrismaticJoint *self) {
    return self->m_lowerTranslation;
}
static float32 b2PrismaticJoint_GetUpperLimit(b2PrismaticJoint *self) {
    return self->m_upperTranslation;
}
static void b2PrismaticJoint_SetLimits(b2PrismaticJoint *self, float32 lower, float32 upper) {
    b2Assert((lower <= upper));
    if (lower != self->m_lowerTranslation || upper != self->m_upperTranslation) {
        b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
        b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
        self->m_lowerTranslation = lower;
        self->m_upperTranslation = upper;
        self->m_impulse.z = 0.0f;
    }
}
static bool b2PrismaticJoint_IsMotorEnabled(b2PrismaticJoint *self) {
    return self->m_enableMotor;
}
static void b2PrismaticJoint_EnableMotor(b2PrismaticJoint *self, bool flag) {
    b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
    b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    self->m_enableMotor = flag;
}
static void b2PrismaticJoint_SetMotorSpeed(b2PrismaticJoint *self, float32 speed) {
    b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
    b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    self->m_motorSpeed = speed;
}
static float32 b2PrismaticJoint_GetMotorSpeed(b2PrismaticJoint *self) {
    return self->m_motorSpeed;
}
static void b2PrismaticJoint_SetMaxMotorForce(b2PrismaticJoint *self, float32 force) {
    b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
    b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    self->m_maxMotorForce = force;
}
static float32 b2PrismaticJoint_GetMaxMotorForce(b2PrismaticJoint *self) {
    return self->m_maxMotorForce;
}
static float32 b2PrismaticJoint_GetMotorForce(b2PrismaticJoint *self, float32 inv_dt) {
    return inv_dt * self->m_motorImpulse;
}
static void b2PrismaticJoint_Dump(b2Joint *self0) {
    b2PrismaticJoint *self = (b2PrismaticJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    b2Log("  b2PrismaticJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.localAnchorA.Set(%.15lef, %.15lef);\n", self->m_localAnchorA.x, self->m_localAnchorA.y);
    b2Log("  jd.localAnchorB.Set(%.15lef, %.15lef);\n", self->m_localAnchorB.x, self->m_localAnchorB.y);
    b2Log("  jd.localAxisA.Set(%.15lef, %.15lef);\n", self->m_localXAxisA.x, self->m_localXAxisA.y);
    b2Log("  jd.referenceAngle = %.15lef;\n", self->m_referenceAngle);
    b2Log("  jd.enableLimit = bool(%d);\n", self->m_enableLimit);
    b2Log("  jd.lowerTranslation = %.15lef;\n", self->m_lowerTranslation);
    b2Log("  jd.upperTranslation = %.15lef;\n", self->m_upperTranslation);
    b2Log("  jd.enableMotor = bool(%d);\n", self->m_enableMotor);
    b2Log("  jd.motorSpeed = %.15lef;\n", self->m_motorSpeed);
    b2Log("  jd.maxMotorForce = %.15lef;\n", self->m_maxMotorForce);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static b2PrismaticJoint *b2PrismaticJoint_ctor(b2PrismaticJoint *self, b2PrismaticJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2PrismaticJoint_vt;
    self->m_localAnchorA = def->localAnchorA;
    self->m_localAnchorB = def->localAnchorB;
    self->m_localXAxisA = def->localAxisA;
    b2Vec2_Normalize(&self->m_localXAxisA);
    self->m_localYAxisA = b2Cross_3(1.0f, self->m_localXAxisA);
    self->m_referenceAngle = def->referenceAngle;
    b2Vec3_SetZero(&self->m_impulse);
    self->m_motorMass = 0.0f;
    self->m_motorImpulse = 0.0f;
    self->m_lowerTranslation = def->lowerTranslation;
    self->m_upperTranslation = def->upperTranslation;
    self->m_maxMotorForce = def->maxMotorForce;
    self->m_motorSpeed = def->motorSpeed;
    self->m_enableLimit = def->enableLimit;
    self->m_enableMotor = def->enableMotor;
    self->m_limitState = e_inactiveLimit;
    b2Vec2_SetZero(&self->m_axis);
    b2Vec2_SetZero(&self->m_perp);
    return self;
}
static void b2PrismaticJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2PrismaticJoint *self = (b2PrismaticJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    b2Vec2 d = b2_sub(b2_add((b2_sub(cB, cA)), rB), rA);
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    {
        self->m_axis = b2Mul_5(qA, self->m_localXAxisA);
        self->m_a1 = b2Cross(b2_add(d, rA), self->m_axis);
        self->m_a2 = b2Cross(rB, self->m_axis);
        self->m_motorMass = mA + mB + iA * self->m_a1 * self->m_a1 + iB * self->m_a2 * self->m_a2;
        if (self->m_motorMass > 0.0f) {
            self->m_motorMass = 1.0f / self->m_motorMass;
        }
    }
    {
        self->m_perp = b2Mul_5(qA, self->m_localYAxisA);
        self->m_s1 = b2Cross(b2_add(d, rA), self->m_perp);
        self->m_s2 = b2Cross(rB, self->m_perp);
        float32 s1test;
        s1test = b2Cross(rA, self->m_perp);
        float32 k11 = mA + mB + iA * self->m_s1 * self->m_s1 + iB * self->m_s2 * self->m_s2;
        float32 k12 = iA * self->m_s1 + iB * self->m_s2;
        float32 k13 = iA * self->m_s1 * self->m_a1 + iB * self->m_s2 * self->m_a2;
        float32 k22 = iA + iB;
        if (k22 == 0.0f) {
            k22 = 1.0f;
        }
        float32 k23 = iA * self->m_a1 + iB * self->m_a2;
        float32 k33 = mA + mB + iA * self->m_a1 * self->m_a1 + iB * self->m_a2 * self->m_a2;
        b2Vec3_Set(&self->m_K.ex, k11, k12, k13);
        b2Vec3_Set(&self->m_K.ey, k12, k22, k23);
        b2Vec3_Set(&self->m_K.ez, k13, k23, k33);
    }
    if (self->m_enableLimit) {
        float32 jointTranslation = b2Dot(self->m_axis, d);
        if (b2Abs(self->m_upperTranslation - self->m_lowerTranslation) < 2.0f * 0.00499999989f) {
            self->m_limitState = e_equalLimits;
        } else if (jointTranslation <= self->m_lowerTranslation) {
            if (self->m_limitState != e_atLowerLimit) {
                self->m_limitState = e_atLowerLimit;
                self->m_impulse.z = 0.0f;
            }
        } else if (jointTranslation >= self->m_upperTranslation) {
            if (self->m_limitState != e_atUpperLimit) {
                self->m_limitState = e_atUpperLimit;
                self->m_impulse.z = 0.0f;
            }
        } else {
            self->m_limitState = e_inactiveLimit;
            self->m_impulse.z = 0.0f;
        }
    } else {
        self->m_limitState = e_inactiveLimit;
        self->m_impulse.z = 0.0f;
    }
    if (self->m_enableMotor == false) {
        self->m_motorImpulse = 0.0f;
    }
    if (data->step.warmStarting) {
        b2Vec3_mulby(&self->m_impulse, data->step.dtRatio);
        self->m_motorImpulse *= data->step.dtRatio;
        b2Vec2 P = b2_add(b2_mul(self->m_impulse.x, self->m_perp), b2_mul((self->m_motorImpulse + self->m_impulse.z), self->m_axis));
        float32 LA = self->m_impulse.x * self->m_s1 + self->m_impulse.y + (self->m_motorImpulse + self->m_impulse.z) * self->m_a1;
        float32 LB = self->m_impulse.x * self->m_s2 + self->m_impulse.y + (self->m_motorImpulse + self->m_impulse.z) * self->m_a2;
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * LA;
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * LB;
    } else {
        b2Vec3_SetZero(&self->m_impulse);
        self->m_motorImpulse = 0.0f;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2PrismaticJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2PrismaticJoint *self = (b2PrismaticJoint *)self0;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    if (self->m_enableMotor && self->m_limitState != e_equalLimits) {
        float32 Cdot = b2Dot(self->m_axis, b2_sub(vB, vA)) + self->m_a2 * wB - self->m_a1 * wA;
        float32 impulse = self->m_motorMass * (self->m_motorSpeed - Cdot);
        float32 oldImpulse = self->m_motorImpulse;
        float32 maxImpulse = data->step.dt * self->m_maxMotorForce;
        self->m_motorImpulse = b2Clamp(self->m_motorImpulse + impulse, -maxImpulse, maxImpulse);
        impulse = self->m_motorImpulse - oldImpulse;
        b2Vec2 P = b2_mul(impulse, self->m_axis);
        float32 LA = impulse * self->m_a1;
        float32 LB = impulse * self->m_a2;
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * LA;
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * LB;
    }
    b2Vec2 Cdot1;
    Cdot1.x = b2Dot(self->m_perp, b2_sub(vB, vA)) + self->m_s2 * wB - self->m_s1 * wA;
    Cdot1.y = wB - wA;
    if (self->m_enableLimit && self->m_limitState != e_inactiveLimit) {
        float32 Cdot2;
        Cdot2 = b2Dot(self->m_axis, b2_sub(vB, vA)) + self->m_a2 * wB - self->m_a1 * wA;
        b2Vec3 Cdot = b2Vec3_make_2(Cdot1.x, Cdot1.y, Cdot2);
        b2Vec3 f1 = self->m_impulse;
        b2Vec3 df = b2Mat33_Solve33(&self->m_K, b2Vec3_neg(&Cdot));
        b2Vec3_addto(&self->m_impulse, df);
        if (self->m_limitState == e_atLowerLimit) {
            self->m_impulse.z = b2Max(self->m_impulse.z, 0.0f);
        } else if (self->m_limitState == e_atUpperLimit) {
            self->m_impulse.z = b2Min(self->m_impulse.z, 0.0f);
        }
        b2Vec2 b = b2_sub(b2Vec2_neg(&Cdot1), b2_mul((self->m_impulse.z - f1.z), b2Vec2_make_2(self->m_K.ez.x, self->m_K.ez.y)));
        b2Vec2 f2r = b2_add(b2Mat33_Solve22(&self->m_K, b), b2Vec2_make_2(f1.x, f1.y));
        self->m_impulse.x = f2r.x;
        self->m_impulse.y = f2r.y;
        df = b2_sub_2(self->m_impulse, f1);
        b2Vec2 P = b2_add(b2_mul(df.x, self->m_perp), b2_mul(df.z, self->m_axis));
        float32 LA = df.x * self->m_s1 + df.y + df.z * self->m_a1;
        float32 LB = df.x * self->m_s2 + df.y + df.z * self->m_a2;
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * LA;
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * LB;
    } else {
        b2Vec2 df = b2Mat33_Solve22(&self->m_K, b2Vec2_neg(&Cdot1));
        self->m_impulse.x += df.x;
        self->m_impulse.y += df.y;
        b2Vec2 P = b2_mul(df.x, self->m_perp);
        float32 LA = df.x * self->m_s1 + df.y;
        float32 LB = df.x * self->m_s2 + df.y;
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * LA;
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * LB;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2PrismaticJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2PrismaticJoint *self = (b2PrismaticJoint *)self0;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    b2Vec2 d = b2_sub(b2_sub(b2_add(cB, rB), cA), rA);
    b2Vec2 axis = b2Mul_5(qA, self->m_localXAxisA);
    float32 a1 = b2Cross(b2_add(d, rA), axis);
    float32 a2 = b2Cross(rB, axis);
    b2Vec2 perp = b2Mul_5(qA, self->m_localYAxisA);
    float32 s1 = b2Cross(b2_add(d, rA), perp);
    float32 s2 = b2Cross(rB, perp);
    b2Vec3 impulse;
    b2Vec2 C1;
    C1.x = b2Dot(perp, d);
    C1.y = aB - aA - self->m_referenceAngle;
    float32 linearError = b2Abs(C1.x);
    float32 angularError = b2Abs(C1.y);
    bool active = false;
    float32 C2 = 0.0f;
    if (self->m_enableLimit) {
        float32 translation = b2Dot(axis, d);
        if (b2Abs(self->m_upperTranslation - self->m_lowerTranslation) < 2.0f * 0.00499999989f) {
            C2 = b2Clamp(translation, -0.200000003f, 0.200000003f);
            linearError = b2Max(linearError, b2Abs(translation));
            active = true;
        } else if (translation <= self->m_lowerTranslation) {
            C2 = b2Clamp(translation - self->m_lowerTranslation + 0.00499999989f, -0.200000003f, 0.0f);
            linearError = b2Max(linearError, self->m_lowerTranslation - translation);
            active = true;
        } else if (translation >= self->m_upperTranslation) {
            C2 = b2Clamp(translation - self->m_upperTranslation - 0.00499999989f, 0.0f, 0.200000003f);
            linearError = b2Max(linearError, translation - self->m_upperTranslation);
            active = true;
        }
    }
    if (active) {
        float32 k11 = mA + mB + iA * s1 * s1 + iB * s2 * s2;
        float32 k12 = iA * s1 + iB * s2;
        float32 k13 = iA * s1 * a1 + iB * s2 * a2;
        float32 k22 = iA + iB;
        if (k22 == 0.0f) {
            k22 = 1.0f;
        }
        float32 k23 = iA * a1 + iB * a2;
        float32 k33 = mA + mB + iA * a1 * a1 + iB * a2 * a2;
        b2Mat33 K;
        b2Vec3_Set(&K.ex, k11, k12, k13);
        b2Vec3_Set(&K.ey, k12, k22, k23);
        b2Vec3_Set(&K.ez, k13, k23, k33);
        b2Vec3 C;
        C.x = C1.x;
        C.y = C1.y;
        C.z = C2;
        impulse = b2Mat33_Solve33(&K, b2Vec3_neg(&C));
    } else {
        float32 k11 = mA + mB + iA * s1 * s1 + iB * s2 * s2;
        float32 k12 = iA * s1 + iB * s2;
        float32 k22 = iA + iB;
        if (k22 == 0.0f) {
            k22 = 1.0f;
        }
        b2Mat22 K;
        b2Vec2_Set(&K.ex, k11, k12);
        b2Vec2_Set(&K.ey, k12, k22);
        b2Vec2 impulse1 = b2Mat22_Solve(&K, b2Vec2_neg(&C1));
        impulse.x = impulse1.x;
        impulse.y = impulse1.y;
        impulse.z = 0.0f;
    }
    b2Vec2 P = b2_add(b2_mul(impulse.x, perp), b2_mul(impulse.z, axis));
    float32 LA = impulse.x * s1 + impulse.y + impulse.z * a1;
    float32 LB = impulse.x * s2 + impulse.y + impulse.z * a2;
    b2Vec2_subfrom(&cA, b2_mul(mA, P));
    aA -= iA * LA;
    b2Vec2_addto(&cB, b2_mul(mB, P));
    aB += iB * LB;
    data->positions[self->m_indexA].c = cA;
    data->positions[self->m_indexA].a = aA;
    data->positions[self->m_indexB].c = cB;
    data->positions[self->m_indexB].a = aB;
    return linearError <= 0.00499999989f && angularError <= (2.0f / 180.0f * 3.14159274f);
}
static void b2PrismaticJoint_dtor(b2Joint *self0) {
    b2PrismaticJoint *self = (b2PrismaticJoint *)self0;
}
static b2WheelJointDef *b2WheelJointDef_ctor(b2WheelJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_wheelJoint;
    b2Vec2_SetZero(&self->localAnchorA);
    b2Vec2_SetZero(&self->localAnchorB);
    b2Vec2_Set(&self->localAxisA, 1.0f, 0.0f);
    self->enableMotor = false;
    self->maxMotorTorque = 0.0f;
    self->motorSpeed = 0.0f;
    self->frequencyHz = 2.0f;
    self->dampingRatio = 0.699999988f;
    return self;
}
static void b2WheelJointDef_Initialize(b2WheelJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor, b2Vec2 axis) {
    ((b2JointDef *)self)->bodyA = bA;
    ((b2JointDef *)self)->bodyB = bB;
    self->localAnchorA = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyA, anchor);
    self->localAnchorB = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyB, anchor);
    self->localAxisA = b2Body_GetLocalVector(((b2JointDef *)self)->bodyA, axis);
}
static b2Vec2 b2WheelJoint_GetAnchorA(b2Joint *self0) {
    b2WheelJoint *self = (b2WheelJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
}
static b2Vec2 b2WheelJoint_GetAnchorB(b2Joint *self0) {
    b2WheelJoint *self = (b2WheelJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static b2Vec2 b2WheelJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2WheelJoint *self = (b2WheelJoint *)self0;
    return b2_mul(inv_dt, (b2_add(b2_mul(self->m_impulse, self->m_ay), b2_mul(self->m_springImpulse, self->m_ax))));
}
static float32 b2WheelJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2WheelJoint *self = (b2WheelJoint *)self0;
    return inv_dt * self->m_motorImpulse;
}
static b2Vec2 b2WheelJoint_GetLocalAxisA(b2WheelJoint *self) {
    return self->m_localXAxisA;
}
static float32 b2WheelJoint_GetJointTranslation(b2WheelJoint *self) {
    b2Body *bA = ((b2Joint *)self)->m_bodyA;
    b2Body *bB = ((b2Joint *)self)->m_bodyB;
    b2Vec2 pA = b2Body_GetWorldPoint(bA, self->m_localAnchorA);
    b2Vec2 pB = b2Body_GetWorldPoint(bB, self->m_localAnchorB);
    b2Vec2 d = b2_sub(pB, pA);
    b2Vec2 axis = b2Body_GetWorldVector(bA, self->m_localXAxisA);
    float32 translation = b2Dot(d, axis);
    return translation;
}
static float32 b2WheelJoint_GetJointSpeed(b2WheelJoint *self) {
    float32 wA = (((b2Joint *)self)->m_bodyA)->m_angularVelocity;
    float32 wB = (((b2Joint *)self)->m_bodyB)->m_angularVelocity;
    return wB - wA;
}
static bool b2WheelJoint_IsMotorEnabled(b2WheelJoint *self) {
    return self->m_enableMotor;
}
static void b2WheelJoint_EnableMotor(b2WheelJoint *self, bool flag) {
    b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
    b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    self->m_enableMotor = flag;
}
static void b2WheelJoint_SetMotorSpeed(b2WheelJoint *self, float32 speed) {
    b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
    b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    self->m_motorSpeed = speed;
}
static float32 b2WheelJoint_GetMotorSpeed(b2WheelJoint *self) {
    return self->m_motorSpeed;
}
static void b2WheelJoint_SetMaxMotorTorque(b2WheelJoint *self, float32 torque) {
    b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
    b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    self->m_maxMotorTorque = torque;
}
static float32 b2WheelJoint_GetMaxMotorTorque(b2WheelJoint *self) {
    return self->m_maxMotorTorque;
}
static float32 b2WheelJoint_GetMotorTorque(b2WheelJoint *self, float32 inv_dt) {
    return inv_dt * self->m_motorImpulse;
}
static void b2WheelJoint_SetSpringFrequencyHz(b2WheelJoint *self, float32 hz) {
    self->m_frequencyHz = hz;
}
static float32 b2WheelJoint_GetSpringFrequencyHz(b2WheelJoint *self) {
    return self->m_frequencyHz;
}
static void b2WheelJoint_SetSpringDampingRatio(b2WheelJoint *self, float32 ratio) {
    self->m_dampingRatio = ratio;
}
static float32 b2WheelJoint_GetSpringDampingRatio(b2WheelJoint *self) {
    return self->m_dampingRatio;
}
static void b2WheelJoint_Dump(b2Joint *self0) {
    b2WheelJoint *self = (b2WheelJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    b2Log("  b2WheelJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.localAnchorA.Set(%.15lef, %.15lef);\n", self->m_localAnchorA.x, self->m_localAnchorA.y);
    b2Log("  jd.localAnchorB.Set(%.15lef, %.15lef);\n", self->m_localAnchorB.x, self->m_localAnchorB.y);
    b2Log("  jd.localAxisA.Set(%.15lef, %.15lef);\n", self->m_localXAxisA.x, self->m_localXAxisA.y);
    b2Log("  jd.enableMotor = bool(%d);\n", self->m_enableMotor);
    b2Log("  jd.motorSpeed = %.15lef;\n", self->m_motorSpeed);
    b2Log("  jd.maxMotorTorque = %.15lef;\n", self->m_maxMotorTorque);
    b2Log("  jd.frequencyHz = %.15lef;\n", self->m_frequencyHz);
    b2Log("  jd.dampingRatio = %.15lef;\n", self->m_dampingRatio);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static b2WheelJoint *b2WheelJoint_ctor(b2WheelJoint *self, b2WheelJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2WheelJoint_vt;
    self->m_localAnchorA = def->localAnchorA;
    self->m_localAnchorB = def->localAnchorB;
    self->m_localXAxisA = def->localAxisA;
    self->m_localYAxisA = b2Cross_3(1.0f, self->m_localXAxisA);
    self->m_mass = 0.0f;
    self->m_impulse = 0.0f;
    self->m_motorMass = 0.0f;
    self->m_motorImpulse = 0.0f;
    self->m_springMass = 0.0f;
    self->m_springImpulse = 0.0f;
    self->m_maxMotorTorque = def->maxMotorTorque;
    self->m_motorSpeed = def->motorSpeed;
    self->m_enableMotor = def->enableMotor;
    self->m_frequencyHz = def->frequencyHz;
    self->m_dampingRatio = def->dampingRatio;
    self->m_bias = 0.0f;
    self->m_gamma = 0.0f;
    b2Vec2_SetZero(&self->m_ax);
    b2Vec2_SetZero(&self->m_ay);
    return self;
}
static void b2WheelJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2WheelJoint *self = (b2WheelJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    b2Vec2 d = b2_sub(b2_sub(b2_add(cB, rB), cA), rA);
    {
        self->m_ay = b2Mul_5(qA, self->m_localYAxisA);
        self->m_sAy = b2Cross(b2_add(d, rA), self->m_ay);
        self->m_sBy = b2Cross(rB, self->m_ay);
        self->m_mass = mA + mB + iA * self->m_sAy * self->m_sAy + iB * self->m_sBy * self->m_sBy;
        if (self->m_mass > 0.0f) {
            self->m_mass = 1.0f / self->m_mass;
        }
    }
    self->m_springMass = 0.0f;
    self->m_bias = 0.0f;
    self->m_gamma = 0.0f;
    if (self->m_frequencyHz > 0.0f) {
        self->m_ax = b2Mul_5(qA, self->m_localXAxisA);
        self->m_sAx = b2Cross(b2_add(d, rA), self->m_ax);
        self->m_sBx = b2Cross(rB, self->m_ax);
        float32 invMass = mA + mB + iA * self->m_sAx * self->m_sAx + iB * self->m_sBx * self->m_sBx;
        if (invMass > 0.0f) {
            self->m_springMass = 1.0f / invMass;
            float32 C = b2Dot(d, self->m_ax);
            float32 omega = 2.0f * 3.14159274f * self->m_frequencyHz;
            float32 d = 2.0f * self->m_springMass * self->m_dampingRatio * omega;
            float32 k = self->m_springMass * omega * omega;
            float32 h = data->step.dt;
            self->m_gamma = h * (d + h * k);
            if (self->m_gamma > 0.0f) {
                self->m_gamma = 1.0f / self->m_gamma;
            }
            self->m_bias = C * h * k * self->m_gamma;
            self->m_springMass = invMass + self->m_gamma;
            if (self->m_springMass > 0.0f) {
                self->m_springMass = 1.0f / self->m_springMass;
            }
        }
    } else {
        self->m_springImpulse = 0.0f;
    }
    if (self->m_enableMotor) {
        self->m_motorMass = iA + iB;
        if (self->m_motorMass > 0.0f) {
            self->m_motorMass = 1.0f / self->m_motorMass;
        }
    } else {
        self->m_motorMass = 0.0f;
        self->m_motorImpulse = 0.0f;
    }
    if (data->step.warmStarting) {
        self->m_impulse *= data->step.dtRatio;
        self->m_springImpulse *= data->step.dtRatio;
        self->m_motorImpulse *= data->step.dtRatio;
        b2Vec2 P = b2_add(b2_mul(self->m_impulse, self->m_ay), b2_mul(self->m_springImpulse, self->m_ax));
        float32 LA = self->m_impulse * self->m_sAy + self->m_springImpulse * self->m_sAx + self->m_motorImpulse;
        float32 LB = self->m_impulse * self->m_sBy + self->m_springImpulse * self->m_sBx + self->m_motorImpulse;
        b2Vec2_subfrom(&vA, b2_mul(self->m_invMassA, P));
        wA -= self->m_invIA * LA;
        b2Vec2_addto(&vB, b2_mul(self->m_invMassB, P));
        wB += self->m_invIB * LB;
    } else {
        self->m_impulse = 0.0f;
        self->m_springImpulse = 0.0f;
        self->m_motorImpulse = 0.0f;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2WheelJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2WheelJoint *self = (b2WheelJoint *)self0;
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    {
        float32 Cdot = b2Dot(self->m_ax, b2_sub(vB, vA)) + self->m_sBx * wB - self->m_sAx * wA;
        float32 impulse = -self->m_springMass * (Cdot + self->m_bias + self->m_gamma * self->m_springImpulse);
        self->m_springImpulse += impulse;
        b2Vec2 P = b2_mul(impulse, self->m_ax);
        float32 LA = impulse * self->m_sAx;
        float32 LB = impulse * self->m_sBx;
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * LA;
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * LB;
    }
    {
        float32 Cdot = wB - wA - self->m_motorSpeed;
        float32 impulse = -self->m_motorMass * Cdot;
        float32 oldImpulse = self->m_motorImpulse;
        float32 maxImpulse = data->step.dt * self->m_maxMotorTorque;
        self->m_motorImpulse = b2Clamp(self->m_motorImpulse + impulse, -maxImpulse, maxImpulse);
        impulse = self->m_motorImpulse - oldImpulse;
        wA -= iA * impulse;
        wB += iB * impulse;
    }
    {
        float32 Cdot = b2Dot(self->m_ay, b2_sub(vB, vA)) + self->m_sBy * wB - self->m_sAy * wA;
        float32 impulse = -self->m_mass * Cdot;
        self->m_impulse += impulse;
        b2Vec2 P = b2_mul(impulse, self->m_ay);
        float32 LA = impulse * self->m_sAy;
        float32 LB = impulse * self->m_sBy;
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * LA;
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * LB;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2WheelJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2WheelJoint *self = (b2WheelJoint *)self0;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    b2Vec2 d = b2_sub(b2_add((b2_sub(cB, cA)), rB), rA);
    b2Vec2 ay = b2Mul_5(qA, self->m_localYAxisA);
    float32 sAy = b2Cross(b2_add(d, rA), ay);
    float32 sBy = b2Cross(rB, ay);
    float32 C = b2Dot(d, ay);
    float32 k = self->m_invMassA + self->m_invMassB + self->m_invIA * self->m_sAy * self->m_sAy + self->m_invIB * self->m_sBy * self->m_sBy;
    float32 impulse;
    if (k != 0.0f) {
        impulse = -C / k;
    } else {
        impulse = 0.0f;
    }
    b2Vec2 P = b2_mul(impulse, ay);
    float32 LA = impulse * sAy;
    float32 LB = impulse * sBy;
    b2Vec2_subfrom(&cA, b2_mul(self->m_invMassA, P));
    aA -= self->m_invIA * LA;
    b2Vec2_addto(&cB, b2_mul(self->m_invMassB, P));
    aB += self->m_invIB * LB;
    data->positions[self->m_indexA].c = cA;
    data->positions[self->m_indexA].a = aA;
    data->positions[self->m_indexB].c = cB;
    data->positions[self->m_indexB].a = aB;
    return b2Abs(C) <= 0.00499999989f;
}
static void b2WheelJoint_dtor(b2Joint *self0) {
    b2WheelJoint *self = (b2WheelJoint *)self0;
}
static b2MouseJointDef *b2MouseJointDef_ctor(b2MouseJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_mouseJoint;
    b2Vec2_Set(&self->target, 0.0f, 0.0f);
    self->maxForce = 0.0f;
    self->frequencyHz = 5.0f;
    self->dampingRatio = 0.699999988f;
    return self;
}
static b2Vec2 b2MouseJoint_GetAnchorA(b2Joint *self0) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
    return self->m_targetA;
}
static b2Vec2 b2MouseJoint_GetAnchorB(b2Joint *self0) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static b2Vec2 b2MouseJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
    return b2_mul(inv_dt, self->m_impulse);
}
static float32 b2MouseJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
    return inv_dt * 0.0f;
}
static void b2MouseJoint_SetTarget(b2MouseJoint *self, b2Vec2 target) {
    if (b2Body_IsAwake(((b2Joint *)self)->m_bodyB) == false) {
        b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
    }
    self->m_targetA = target;
}
static b2Vec2 b2MouseJoint_GetTarget(b2MouseJoint *self) {
    return self->m_targetA;
}
static void b2MouseJoint_SetMaxForce(b2MouseJoint *self, float32 force) {
    self->m_maxForce = force;
}
static float32 b2MouseJoint_GetMaxForce(b2MouseJoint *self) {
    return self->m_maxForce;
}
static void b2MouseJoint_SetFrequency(b2MouseJoint *self, float32 hz) {
    self->m_frequencyHz = hz;
}
static float32 b2MouseJoint_GetFrequency(b2MouseJoint *self) {
    return self->m_frequencyHz;
}
static void b2MouseJoint_SetDampingRatio(b2MouseJoint *self, float32 ratio) {
    self->m_dampingRatio = ratio;
}
static float32 b2MouseJoint_GetDampingRatio(b2MouseJoint *self) {
    return self->m_dampingRatio;
}
static void b2MouseJoint_Dump(b2Joint *self0) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
    b2Log("Mouse joint dumping is not supported.\n");
}
static void b2MouseJoint_ShiftOrigin(b2Joint *self0, b2Vec2 newOrigin) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
    b2Vec2_subfrom(&self->m_targetA, newOrigin);
}
static b2MouseJoint *b2MouseJoint_ctor(b2MouseJoint *self, b2MouseJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2MouseJoint_vt;
    b2Assert((b2Vec2_IsValid(&def->target)));
    b2Assert((b2IsValid(def->maxForce) && def->maxForce >= 0.0f));
    b2Assert((b2IsValid(def->frequencyHz) && def->frequencyHz >= 0.0f));
    b2Assert((b2IsValid(def->dampingRatio) && def->dampingRatio >= 0.0f));
    self->m_targetA = def->target;
    self->m_localAnchorB = b2MulT_5(b2Body_GetTransform(((b2Joint *)self)->m_bodyB), self->m_targetA);
    self->m_maxForce = def->maxForce;
    b2Vec2_SetZero(&self->m_impulse);
    self->m_frequencyHz = def->frequencyHz;
    self->m_dampingRatio = def->dampingRatio;
    self->m_beta = 0.0f;
    self->m_gamma = 0.0f;
    return self;
}
static void b2MouseJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qB = b2Rot_make_2(aB);
    float32 mass = b2Body_GetMass(((b2Joint *)self)->m_bodyB);
    float32 omega = 2.0f * 3.14159274f * self->m_frequencyHz;
    float32 d = 2.0f * mass * self->m_dampingRatio * omega;
    float32 k = mass * (omega * omega);
    float32 h = data->step.dt;
    b2Assert((d + h * k > 1.1920929E-7f));
    self->m_gamma = h * (d + h * k);
    if (self->m_gamma != 0.0f) {
        self->m_gamma = 1.0f / self->m_gamma;
    }
    self->m_beta = h * k * self->m_gamma;
    self->m_rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    b2Mat22 K;
    K.ex.x = self->m_invMassB + self->m_invIB * self->m_rB.y * self->m_rB.y + self->m_gamma;
    K.ex.y = -self->m_invIB * self->m_rB.x * self->m_rB.y;
    K.ey.x = K.ex.y;
    K.ey.y = self->m_invMassB + self->m_invIB * self->m_rB.x * self->m_rB.x + self->m_gamma;
    self->m_mass = b2Mat22_GetInverse(&K);
    self->m_C = b2_sub(b2_add(cB, self->m_rB), self->m_targetA);
    b2Vec2_mulby(&self->m_C, self->m_beta);
    wB *= 0.980000019f;
    if (data->step.warmStarting) {
        b2Vec2_mulby(&self->m_impulse, data->step.dtRatio);
        b2Vec2_addto(&vB, b2_mul(self->m_invMassB, self->m_impulse));
        wB += self->m_invIB * b2Cross(self->m_rB, self->m_impulse);
    } else {
        b2Vec2_SetZero(&self->m_impulse);
    }
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2MouseJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Vec2 Cdot = b2_add(vB, b2Cross_3(wB, self->m_rB));
    b2Vec2 impulse = b2Mul(self->m_mass, b2Vec2_neg((b2Vec2[1]){(b2_add(b2_add(Cdot, self->m_C), b2_mul(self->m_gamma, self->m_impulse)))}));
    b2Vec2 oldImpulse = self->m_impulse;
    b2Vec2_addto(&self->m_impulse, impulse);
    float32 maxImpulse = data->step.dt * self->m_maxForce;
    if (b2Vec2_LengthSquared(&self->m_impulse) > maxImpulse * maxImpulse) {
        b2Vec2_mulby(&self->m_impulse, maxImpulse / b2Vec2_Length(&self->m_impulse));
    }
    impulse = b2_sub(self->m_impulse, oldImpulse);
    b2Vec2_addto(&vB, b2_mul(self->m_invMassB, impulse));
    wB += self->m_invIB * b2Cross(self->m_rB, impulse);
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2MouseJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
    ((void)((*data)));
    return true;
}
static void b2MouseJoint_dtor(b2Joint *self0) {
    b2MouseJoint *self = (b2MouseJoint *)self0;
}
static b2PulleyJointDef *b2PulleyJointDef_ctor(b2PulleyJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_pulleyJoint;
    b2Vec2_Set(&self->groundAnchorA, -1.0f, 1.0f);
    b2Vec2_Set(&self->groundAnchorB, 1.0f, 1.0f);
    b2Vec2_Set(&self->localAnchorA, -1.0f, 0.0f);
    b2Vec2_Set(&self->localAnchorB, 1.0f, 0.0f);
    self->lengthA = 0.0f;
    self->lengthB = 0.0f;
    self->ratio = 1.0f;
    ((b2JointDef *)self)->collideConnected = true;
    return self;
}
static void b2PulleyJointDef_Initialize(b2PulleyJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 groundA, b2Vec2 groundB, b2Vec2 anchorA, b2Vec2 anchorB, float32 r) {
    ((b2JointDef *)self)->bodyA = bA;
    ((b2JointDef *)self)->bodyB = bB;
    self->groundAnchorA = groundA;
    self->groundAnchorB = groundB;
    self->localAnchorA = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyA, anchorA);
    self->localAnchorB = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyB, anchorB);
    b2Vec2 dA = b2_sub(anchorA, groundA);
    self->lengthA = b2Vec2_Length(&dA);
    b2Vec2 dB = b2_sub(anchorB, groundB);
    self->lengthB = b2Vec2_Length(&dB);
    self->ratio = r;
    b2Assert((self->ratio > 1.1920929E-7f));
}
static b2Vec2 b2PulleyJoint_GetAnchorA(b2Joint *self0) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
}
static b2Vec2 b2PulleyJoint_GetAnchorB(b2Joint *self0) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static b2Vec2 b2PulleyJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
    b2Vec2 P = b2_mul(self->m_impulse, self->m_uB);
    return b2_mul(inv_dt, P);
}
static float32 b2PulleyJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
    ((void)inv_dt);
    return 0.0f;
}
static b2Vec2 b2PulleyJoint_GetGroundAnchorA(b2PulleyJoint *self) {
    return self->m_groundAnchorA;
}
static b2Vec2 b2PulleyJoint_GetGroundAnchorB(b2PulleyJoint *self) {
    return self->m_groundAnchorB;
}
static float32 b2PulleyJoint_GetLengthA(b2PulleyJoint *self) {
    return self->m_lengthA;
}
static float32 b2PulleyJoint_GetLengthB(b2PulleyJoint *self) {
    return self->m_lengthB;
}
static float32 b2PulleyJoint_GetRatio(b2PulleyJoint *self) {
    return self->m_ratio;
}
static void b2PulleyJoint_Dump(b2Joint *self0) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    b2Log("  b2PulleyJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.groundAnchorA.Set(%.15lef, %.15lef);\n", self->m_groundAnchorA.x, self->m_groundAnchorA.y);
    b2Log("  jd.groundAnchorB.Set(%.15lef, %.15lef);\n", self->m_groundAnchorB.x, self->m_groundAnchorB.y);
    b2Log("  jd.localAnchorA.Set(%.15lef, %.15lef);\n", self->m_localAnchorA.x, self->m_localAnchorA.y);
    b2Log("  jd.localAnchorB.Set(%.15lef, %.15lef);\n", self->m_localAnchorB.x, self->m_localAnchorB.y);
    b2Log("  jd.lengthA = %.15lef;\n", self->m_lengthA);
    b2Log("  jd.lengthB = %.15lef;\n", self->m_lengthB);
    b2Log("  jd.ratio = %.15lef;\n", self->m_ratio);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static void b2PulleyJoint_ShiftOrigin(b2Joint *self0, b2Vec2 newOrigin) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
    b2Vec2_subfrom(&self->m_groundAnchorA, newOrigin);
    b2Vec2_subfrom(&self->m_groundAnchorB, newOrigin);
}
static b2PulleyJoint *b2PulleyJoint_ctor(b2PulleyJoint *self, b2PulleyJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2PulleyJoint_vt;
    self->m_groundAnchorA = def->groundAnchorA;
    self->m_groundAnchorB = def->groundAnchorB;
    self->m_localAnchorA = def->localAnchorA;
    self->m_localAnchorB = def->localAnchorB;
    self->m_lengthA = def->lengthA;
    self->m_lengthB = def->lengthB;
    b2Assert((def->ratio != 0.0f));
    self->m_ratio = def->ratio;
    self->m_constant = def->lengthA + self->m_ratio * def->lengthB;
    self->m_impulse = 0.0f;
    return self;
}
static void b2PulleyJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    self->m_rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    self->m_rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    self->m_uA = b2_sub(b2_add(cA, self->m_rA), self->m_groundAnchorA);
    self->m_uB = b2_sub(b2_add(cB, self->m_rB), self->m_groundAnchorB);
    float32 lengthA = b2Vec2_Length(&self->m_uA);
    float32 lengthB = b2Vec2_Length(&self->m_uB);
    if (lengthA > 10.0f * 0.00499999989f) {
        b2Vec2_mulby(&self->m_uA, 1.0f / lengthA);
    } else {
        b2Vec2_SetZero(&self->m_uA);
    }
    if (lengthB > 10.0f * 0.00499999989f) {
        b2Vec2_mulby(&self->m_uB, 1.0f / lengthB);
    } else {
        b2Vec2_SetZero(&self->m_uB);
    }
    float32 ruA = b2Cross(self->m_rA, self->m_uA);
    float32 ruB = b2Cross(self->m_rB, self->m_uB);
    float32 mA = self->m_invMassA + self->m_invIA * ruA * ruA;
    float32 mB = self->m_invMassB + self->m_invIB * ruB * ruB;
    self->m_mass = mA + self->m_ratio * self->m_ratio * mB;
    if (self->m_mass > 0.0f) {
        self->m_mass = 1.0f / self->m_mass;
    }
    if (data->step.warmStarting) {
        self->m_impulse *= data->step.dtRatio;
        b2Vec2 PA = b2_mul(-(self->m_impulse), self->m_uA);
        b2Vec2 PB = b2_mul((-self->m_ratio * self->m_impulse), self->m_uB);
        b2Vec2_addto(&vA, b2_mul(self->m_invMassA, PA));
        wA += self->m_invIA * b2Cross(self->m_rA, PA);
        b2Vec2_addto(&vB, b2_mul(self->m_invMassB, PB));
        wB += self->m_invIB * b2Cross(self->m_rB, PB);
    } else {
        self->m_impulse = 0.0f;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2PulleyJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Vec2 vpA = b2_add(vA, b2Cross_3(wA, self->m_rA));
    b2Vec2 vpB = b2_add(vB, b2Cross_3(wB, self->m_rB));
    float32 Cdot = -b2Dot(self->m_uA, vpA) - self->m_ratio * b2Dot(self->m_uB, vpB);
    float32 impulse = -self->m_mass * Cdot;
    self->m_impulse += impulse;
    b2Vec2 PA = b2_mul(-impulse, self->m_uA);
    b2Vec2 PB = b2_mul(-self->m_ratio * impulse, self->m_uB);
    b2Vec2_addto(&vA, b2_mul(self->m_invMassA, PA));
    wA += self->m_invIA * b2Cross(self->m_rA, PA);
    b2Vec2_addto(&vB, b2_mul(self->m_invMassB, PB));
    wB += self->m_invIB * b2Cross(self->m_rB, PB);
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2PulleyJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    b2Vec2 uA = b2_sub(b2_add(cA, rA), self->m_groundAnchorA);
    b2Vec2 uB = b2_sub(b2_add(cB, rB), self->m_groundAnchorB);
    float32 lengthA = b2Vec2_Length(&uA);
    float32 lengthB = b2Vec2_Length(&uB);
    if (lengthA > 10.0f * 0.00499999989f) {
        b2Vec2_mulby(&uA, 1.0f / lengthA);
    } else {
        b2Vec2_SetZero(&uA);
    }
    if (lengthB > 10.0f * 0.00499999989f) {
        b2Vec2_mulby(&uB, 1.0f / lengthB);
    } else {
        b2Vec2_SetZero(&uB);
    }
    float32 ruA = b2Cross(rA, uA);
    float32 ruB = b2Cross(rB, uB);
    float32 mA = self->m_invMassA + self->m_invIA * ruA * ruA;
    float32 mB = self->m_invMassB + self->m_invIB * ruB * ruB;
    float32 mass = mA + self->m_ratio * self->m_ratio * mB;
    if (mass > 0.0f) {
        mass = 1.0f / mass;
    }
    float32 C = self->m_constant - lengthA - self->m_ratio * lengthB;
    float32 linearError = b2Abs(C);
    float32 impulse = -mass * C;
    b2Vec2 PA = b2_mul(-impulse, uA);
    b2Vec2 PB = b2_mul(-self->m_ratio * impulse, uB);
    b2Vec2_addto(&cA, b2_mul(self->m_invMassA, PA));
    aA += self->m_invIA * b2Cross(rA, PA);
    b2Vec2_addto(&cB, b2_mul(self->m_invMassB, PB));
    aB += self->m_invIB * b2Cross(rB, PB);
    data->positions[self->m_indexA].c = cA;
    data->positions[self->m_indexA].a = aA;
    data->positions[self->m_indexB].c = cB;
    data->positions[self->m_indexB].a = aB;
    return linearError < 0.00499999989f;
}
static void b2PulleyJoint_dtor(b2Joint *self0) {
    b2PulleyJoint *self = (b2PulleyJoint *)self0;
}
static b2WeldJointDef *b2WeldJointDef_ctor(b2WeldJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_weldJoint;
    b2Vec2_Set(&self->localAnchorA, 0.0f, 0.0f);
    b2Vec2_Set(&self->localAnchorB, 0.0f, 0.0f);
    self->referenceAngle = 0.0f;
    self->frequencyHz = 0.0f;
    self->dampingRatio = 0.0f;
    return self;
}
static void b2WeldJointDef_Initialize(b2WeldJointDef *self, b2Body *bA, b2Body *bB, b2Vec2 anchor) {
    ((b2JointDef *)self)->bodyA = bA;
    ((b2JointDef *)self)->bodyB = bB;
    self->localAnchorA = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyA, anchor);
    self->localAnchorB = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyB, anchor);
    self->referenceAngle = b2Body_GetAngle(((b2JointDef *)self)->bodyB) - b2Body_GetAngle(((b2JointDef *)self)->bodyA);
}
static b2Vec2 b2WeldJoint_GetAnchorA(b2Joint *self0) {
    b2WeldJoint *self = (b2WeldJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
}
static b2Vec2 b2WeldJoint_GetAnchorB(b2Joint *self0) {
    b2WeldJoint *self = (b2WeldJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static b2Vec2 b2WeldJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2WeldJoint *self = (b2WeldJoint *)self0;
    b2Vec2 P = b2Vec2_make_2(self->m_impulse.x, self->m_impulse.y);
    return b2_mul(inv_dt, P);
}
static float32 b2WeldJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2WeldJoint *self = (b2WeldJoint *)self0;
    return inv_dt * self->m_impulse.z;
}
static float32 b2WeldJoint_GetReferenceAngle(b2WeldJoint *self) {
    return self->m_referenceAngle;
}
static void b2WeldJoint_SetFrequency(b2WeldJoint *self, float32 hz) {
    self->m_frequencyHz = hz;
}
static float32 b2WeldJoint_GetFrequency(b2WeldJoint *self) {
    return self->m_frequencyHz;
}
static void b2WeldJoint_SetDampingRatio(b2WeldJoint *self, float32 ratio) {
    self->m_dampingRatio = ratio;
}
static float32 b2WeldJoint_GetDampingRatio(b2WeldJoint *self) {
    return self->m_dampingRatio;
}
static void b2WeldJoint_Dump(b2Joint *self0) {
    b2WeldJoint *self = (b2WeldJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    b2Log("  b2WeldJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.localAnchorA.Set(%.15lef, %.15lef);\n", self->m_localAnchorA.x, self->m_localAnchorA.y);
    b2Log("  jd.localAnchorB.Set(%.15lef, %.15lef);\n", self->m_localAnchorB.x, self->m_localAnchorB.y);
    b2Log("  jd.referenceAngle = %.15lef;\n", self->m_referenceAngle);
    b2Log("  jd.frequencyHz = %.15lef;\n", self->m_frequencyHz);
    b2Log("  jd.dampingRatio = %.15lef;\n", self->m_dampingRatio);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static b2WeldJoint *b2WeldJoint_ctor(b2WeldJoint *self, b2WeldJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2WeldJoint_vt;
    self->m_localAnchorA = def->localAnchorA;
    self->m_localAnchorB = def->localAnchorB;
    self->m_referenceAngle = def->referenceAngle;
    self->m_frequencyHz = def->frequencyHz;
    self->m_dampingRatio = def->dampingRatio;
    b2Vec3_SetZero(&self->m_impulse);
    return self;
}
static void b2WeldJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2WeldJoint *self = (b2WeldJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    self->m_rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    self->m_rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    b2Mat33 K;
    K.ex.x = mA + mB + self->m_rA.y * self->m_rA.y * iA + self->m_rB.y * self->m_rB.y * iB;
    K.ey.x = -self->m_rA.y * self->m_rA.x * iA - self->m_rB.y * self->m_rB.x * iB;
    K.ez.x = -self->m_rA.y * iA - self->m_rB.y * iB;
    K.ex.y = K.ey.x;
    K.ey.y = mA + mB + self->m_rA.x * self->m_rA.x * iA + self->m_rB.x * self->m_rB.x * iB;
    K.ez.y = self->m_rA.x * iA + self->m_rB.x * iB;
    K.ex.z = K.ez.x;
    K.ey.z = K.ez.y;
    K.ez.z = iA + iB;
    if (self->m_frequencyHz > 0.0f) {
        b2Mat33_GetInverse22(&K, &self->m_mass);
        float32 invM = iA + iB;
        float32 m = invM > 0.0f ? 1.0f / invM : 0.0f;
        float32 C = aB - aA - self->m_referenceAngle;
        float32 omega = 2.0f * 3.14159274f * self->m_frequencyHz;
        float32 d = 2.0f * m * self->m_dampingRatio * omega;
        float32 k = m * omega * omega;
        float32 h = data->step.dt;
        self->m_gamma = h * (d + h * k);
        self->m_gamma = self->m_gamma != 0.0f ? 1.0f / self->m_gamma : 0.0f;
        self->m_bias = C * h * k * self->m_gamma;
        invM += self->m_gamma;
        self->m_mass.ez.z = invM != 0.0f ? 1.0f / invM : 0.0f;
    } else if (K.ez.z == 0.0f) {
        b2Mat33_GetInverse22(&K, &self->m_mass);
        self->m_gamma = 0.0f;
        self->m_bias = 0.0f;
    } else {
        b2Mat33_GetSymInverse33(&K, &self->m_mass);
        self->m_gamma = 0.0f;
        self->m_bias = 0.0f;
    }
    if (data->step.warmStarting) {
        b2Vec3_mulby(&self->m_impulse, data->step.dtRatio);
        b2Vec2 P = b2Vec2_make_2(self->m_impulse.x, self->m_impulse.y);
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * (b2Cross(self->m_rA, P) + self->m_impulse.z);
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * (b2Cross(self->m_rB, P) + self->m_impulse.z);
    } else {
        b2Vec3_SetZero(&self->m_impulse);
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2WeldJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2WeldJoint *self = (b2WeldJoint *)self0;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    if (self->m_frequencyHz > 0.0f) {
        float32 Cdot2 = wB - wA;
        float32 impulse2 = -self->m_mass.ez.z * (Cdot2 + self->m_bias + self->m_gamma * self->m_impulse.z);
        self->m_impulse.z += impulse2;
        wA -= iA * impulse2;
        wB += iB * impulse2;
        b2Vec2 Cdot1 = b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, self->m_rB)), vA), b2Cross_3(wA, self->m_rA));
        b2Vec2 impulse1 = b2Vec2_neg((b2Vec2[1]){b2Mul22(self->m_mass, Cdot1)});
        self->m_impulse.x += impulse1.x;
        self->m_impulse.y += impulse1.y;
        b2Vec2 P = impulse1;
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * b2Cross(self->m_rA, P);
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * b2Cross(self->m_rB, P);
    } else {
        b2Vec2 Cdot1 = b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, self->m_rB)), vA), b2Cross_3(wA, self->m_rA));
        float32 Cdot2 = wB - wA;
        b2Vec3 Cdot = b2Vec3_make_2(Cdot1.x, Cdot1.y, Cdot2);
        b2Vec3 impulse = b2Vec3_neg((b2Vec3[1]){b2Mul_3(self->m_mass, Cdot)});
        b2Vec3_addto(&self->m_impulse, impulse);
        b2Vec2 P = b2Vec2_make_2(impulse.x, impulse.y);
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * (b2Cross(self->m_rA, P) + impulse.z);
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * (b2Cross(self->m_rB, P) + impulse.z);
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2WeldJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2WeldJoint *self = (b2WeldJoint *)self0;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    float32 positionError;
    float32 angularError;
    b2Mat33 K;
    K.ex.x = mA + mB + rA.y * rA.y * iA + rB.y * rB.y * iB;
    K.ey.x = -rA.y * rA.x * iA - rB.y * rB.x * iB;
    K.ez.x = -rA.y * iA - rB.y * iB;
    K.ex.y = K.ey.x;
    K.ey.y = mA + mB + rA.x * rA.x * iA + rB.x * rB.x * iB;
    K.ez.y = rA.x * iA + rB.x * iB;
    K.ex.z = K.ez.x;
    K.ey.z = K.ez.y;
    K.ez.z = iA + iB;
    if (self->m_frequencyHz > 0.0f) {
        b2Vec2 C1 = b2_sub(b2_sub(b2_add(cB, rB), cA), rA);
        positionError = b2Vec2_Length(&C1);
        angularError = 0.0f;
        b2Vec2 P = b2Vec2_neg((b2Vec2[1]){b2Mat33_Solve22(&K, C1)});
        b2Vec2_subfrom(&cA, b2_mul(mA, P));
        aA -= iA * b2Cross(rA, P);
        b2Vec2_addto(&cB, b2_mul(mB, P));
        aB += iB * b2Cross(rB, P);
    } else {
        b2Vec2 C1 = b2_sub(b2_sub(b2_add(cB, rB), cA), rA);
        float32 C2 = aB - aA - self->m_referenceAngle;
        positionError = b2Vec2_Length(&C1);
        angularError = b2Abs(C2);
        b2Vec3 C = b2Vec3_make_2(C1.x, C1.y, C2);
        b2Vec3 impulse;
        if (K.ez.z > 0.0f) {
            impulse = b2Vec3_neg((b2Vec3[1]){b2Mat33_Solve33(&K, C)});
        } else {
            b2Vec2 impulse2 = b2Vec2_neg((b2Vec2[1]){b2Mat33_Solve22(&K, C1)});
            b2Vec3_Set(&impulse, impulse2.x, impulse2.y, 0.0f);
        }
        b2Vec2 P = b2Vec2_make_2(impulse.x, impulse.y);
        b2Vec2_subfrom(&cA, b2_mul(mA, P));
        aA -= iA * (b2Cross(rA, P) + impulse.z);
        b2Vec2_addto(&cB, b2_mul(mB, P));
        aB += iB * (b2Cross(rB, P) + impulse.z);
    }
    data->positions[self->m_indexA].c = cA;
    data->positions[self->m_indexA].a = aA;
    data->positions[self->m_indexB].c = cB;
    data->positions[self->m_indexB].a = aB;
    return positionError <= 0.00499999989f && angularError <= (2.0f / 180.0f * 3.14159274f);
}
static void b2WeldJoint_dtor(b2Joint *self0) {
    b2WeldJoint *self = (b2WeldJoint *)self0;
}
static b2RopeJointDef *b2RopeJointDef_ctor(b2RopeJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_ropeJoint;
    b2Vec2_Set(&self->localAnchorA, -1.0f, 0.0f);
    b2Vec2_Set(&self->localAnchorB, 1.0f, 0.0f);
    self->maxLength = 0.0f;
    return self;
}
static b2Vec2 b2RopeJoint_GetAnchorA(b2Joint *self0) {
    b2RopeJoint *self = (b2RopeJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyA, self->m_localAnchorA);
}
static b2Vec2 b2RopeJoint_GetAnchorB(b2Joint *self0) {
    b2RopeJoint *self = (b2RopeJoint *)self0;
    return b2Body_GetWorldPoint(((b2Joint *)self)->m_bodyB, self->m_localAnchorB);
}
static b2Vec2 b2RopeJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2RopeJoint *self = (b2RopeJoint *)self0;
    b2Vec2 F = b2_mul((inv_dt * self->m_impulse), self->m_u);
    return F;
}
static float32 b2RopeJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2RopeJoint *self = (b2RopeJoint *)self0;
    ((void)inv_dt);
    return 0.0f;
}
static void b2RopeJoint_SetMaxLength(b2RopeJoint *self, float32 length) {
    self->m_maxLength = length;
}
static float32 b2RopeJoint_GetMaxLength(b2RopeJoint *self) {
    return self->m_maxLength;
}
static void b2RopeJoint_Dump(b2Joint *self0) {
    b2RopeJoint *self = (b2RopeJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    b2Log("  b2RopeJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.localAnchorA.Set(%.15lef, %.15lef);\n", self->m_localAnchorA.x, self->m_localAnchorA.y);
    b2Log("  jd.localAnchorB.Set(%.15lef, %.15lef);\n", self->m_localAnchorB.x, self->m_localAnchorB.y);
    b2Log("  jd.maxLength = %.15lef;\n", self->m_maxLength);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static b2RopeJoint *b2RopeJoint_ctor(b2RopeJoint *self, b2RopeJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2RopeJoint_vt;
    self->m_localAnchorA = def->localAnchorA;
    self->m_localAnchorB = def->localAnchorB;
    self->m_maxLength = def->maxLength;
    self->m_mass = 0.0f;
    self->m_impulse = 0.0f;
    self->m_state = e_inactiveLimit;
    self->m_length = 0.0f;
    return self;
}
static void b2RopeJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2RopeJoint *self = (b2RopeJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    self->m_rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    self->m_rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    self->m_u = b2_sub(b2_sub(b2_add(cB, self->m_rB), cA), self->m_rA);
    self->m_length = b2Vec2_Length(&self->m_u);
    float32 C = self->m_length - self->m_maxLength;
    if (C > 0.0f) {
        self->m_state = e_atUpperLimit;
    } else {
        self->m_state = e_inactiveLimit;
    }
    if (self->m_length > 0.00499999989f) {
        b2Vec2_mulby(&self->m_u, 1.0f / self->m_length);
    } else {
        b2Vec2_SetZero(&self->m_u);
        self->m_mass = 0.0f;
        self->m_impulse = 0.0f;
        return;
    }
    float32 crA = b2Cross(self->m_rA, self->m_u);
    float32 crB = b2Cross(self->m_rB, self->m_u);
    float32 invMass = self->m_invMassA + self->m_invIA * crA * crA + self->m_invMassB + self->m_invIB * crB * crB;
    self->m_mass = invMass != 0.0f ? 1.0f / invMass : 0.0f;
    if (data->step.warmStarting) {
        self->m_impulse *= data->step.dtRatio;
        b2Vec2 P = b2_mul(self->m_impulse, self->m_u);
        b2Vec2_subfrom(&vA, b2_mul(self->m_invMassA, P));
        wA -= self->m_invIA * b2Cross(self->m_rA, P);
        b2Vec2_addto(&vB, b2_mul(self->m_invMassB, P));
        wB += self->m_invIB * b2Cross(self->m_rB, P);
    } else {
        self->m_impulse = 0.0f;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2RopeJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2RopeJoint *self = (b2RopeJoint *)self0;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Vec2 vpA = b2_add(vA, b2Cross_3(wA, self->m_rA));
    b2Vec2 vpB = b2_add(vB, b2Cross_3(wB, self->m_rB));
    float32 C = self->m_length - self->m_maxLength;
    float32 Cdot = b2Dot(self->m_u, b2_sub(vpB, vpA));
    if (C < 0.0f) {
        Cdot += data->step.inv_dt * C;
    }
    float32 impulse = -self->m_mass * Cdot;
    float32 oldImpulse = self->m_impulse;
    self->m_impulse = b2Min(0.0f, self->m_impulse + impulse);
    impulse = self->m_impulse - oldImpulse;
    b2Vec2 P = b2_mul(impulse, self->m_u);
    b2Vec2_subfrom(&vA, b2_mul(self->m_invMassA, P));
    wA -= self->m_invIA * b2Cross(self->m_rA, P);
    b2Vec2_addto(&vB, b2_mul(self->m_invMassB, P));
    wB += self->m_invIB * b2Cross(self->m_rB, P);
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2RopeJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2RopeJoint *self = (b2RopeJoint *)self0;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    b2Vec2 rA = b2Mul_5(qA, b2_sub(self->m_localAnchorA, self->m_localCenterA));
    b2Vec2 rB = b2Mul_5(qB, b2_sub(self->m_localAnchorB, self->m_localCenterB));
    b2Vec2 u = b2_sub(b2_sub(b2_add(cB, rB), cA), rA);
    float32 length = b2Vec2_Normalize(&u);
    float32 C = length - self->m_maxLength;
    C = b2Clamp(C, 0.0f, 0.200000003f);
    float32 impulse = -self->m_mass * C;
    b2Vec2 P = b2_mul(impulse, u);
    b2Vec2_subfrom(&cA, b2_mul(self->m_invMassA, P));
    aA -= self->m_invIA * b2Cross(rA, P);
    b2Vec2_addto(&cB, b2_mul(self->m_invMassB, P));
    aB += self->m_invIB * b2Cross(rB, P);
    data->positions[self->m_indexA].c = cA;
    data->positions[self->m_indexA].a = aA;
    data->positions[self->m_indexB].c = cB;
    data->positions[self->m_indexB].a = aB;
    return length - self->m_maxLength < 0.00499999989f;
}
static void b2RopeJoint_dtor(b2Joint *self0) {
    b2RopeJoint *self = (b2RopeJoint *)self0;
}
static b2MotorJointDef *b2MotorJointDef_ctor(b2MotorJointDef *self) {
    b2JointDef_ctor((b2JointDef *)self);
    ((b2JointDef *)self)->type = e_motorJoint;
    b2Vec2_SetZero(&self->linearOffset);
    self->angularOffset = 0.0f;
    self->maxForce = 1.0f;
    self->maxTorque = 1.0f;
    self->correctionFactor = 0.300000012f;
    return self;
}
static void b2MotorJointDef_Initialize(b2MotorJointDef *self, b2Body *bA, b2Body *bB) {
    ((b2JointDef *)self)->bodyA = bA;
    ((b2JointDef *)self)->bodyB = bB;
    b2Vec2 xB = b2Body_GetPosition(((b2JointDef *)self)->bodyB);
    self->linearOffset = b2Body_GetLocalPoint(((b2JointDef *)self)->bodyA, xB);
    float32 angleA = b2Body_GetAngle(((b2JointDef *)self)->bodyA);
    float32 angleB = b2Body_GetAngle(((b2JointDef *)self)->bodyB);
    self->angularOffset = angleB - angleA;
}
static b2Vec2 b2MotorJoint_GetAnchorA(b2Joint *self0) {
    b2MotorJoint *self = (b2MotorJoint *)self0;
    return b2Body_GetPosition(((b2Joint *)self)->m_bodyA);
}
static b2Vec2 b2MotorJoint_GetAnchorB(b2Joint *self0) {
    b2MotorJoint *self = (b2MotorJoint *)self0;
    return b2Body_GetPosition(((b2Joint *)self)->m_bodyB);
}
static b2Vec2 b2MotorJoint_GetReactionForce(b2Joint *self0, float32 inv_dt) {
    b2MotorJoint *self = (b2MotorJoint *)self0;
    return b2_mul(inv_dt, self->m_linearImpulse);
}
static float32 b2MotorJoint_GetReactionTorque(b2Joint *self0, float32 inv_dt) {
    b2MotorJoint *self = (b2MotorJoint *)self0;
    return inv_dt * self->m_angularImpulse;
}
static void b2MotorJoint_SetLinearOffset(b2MotorJoint *self, b2Vec2 linearOffset) {
    if (linearOffset.x != self->m_linearOffset.x || linearOffset.y != self->m_linearOffset.y) {
        b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
        b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
        self->m_linearOffset = linearOffset;
    }
}
static b2Vec2 b2MotorJoint_GetLinearOffset(b2MotorJoint *self) {
    return self->m_linearOffset;
}
static void b2MotorJoint_SetAngularOffset(b2MotorJoint *self, float32 angularOffset) {
    if (angularOffset != self->m_angularOffset) {
        b2Body_SetAwake(((b2Joint *)self)->m_bodyA, true);
        b2Body_SetAwake(((b2Joint *)self)->m_bodyB, true);
        self->m_angularOffset = angularOffset;
    }
}
static float32 b2MotorJoint_GetAngularOffset(b2MotorJoint *self) {
    return self->m_angularOffset;
}
static void b2MotorJoint_SetMaxForce(b2MotorJoint *self, float32 force) {
    b2Assert((b2IsValid(force) && force >= 0.0f));
    self->m_maxForce = force;
}
static float32 b2MotorJoint_GetMaxForce(b2MotorJoint *self) {
    return self->m_maxForce;
}
static void b2MotorJoint_SetMaxTorque(b2MotorJoint *self, float32 torque) {
    b2Assert((b2IsValid(torque) && torque >= 0.0f));
    self->m_maxTorque = torque;
}
static float32 b2MotorJoint_GetMaxTorque(b2MotorJoint *self) {
    return self->m_maxTorque;
}
static void b2MotorJoint_SetCorrectionFactor(b2MotorJoint *self, float32 factor) {
    b2Assert((b2IsValid(factor) && 0.0f <= factor && factor <= 1.0f));
    self->m_correctionFactor = factor;
}
static float32 b2MotorJoint_GetCorrectionFactor(b2MotorJoint *self) {
    return self->m_correctionFactor;
}
static void b2MotorJoint_Dump(b2Joint *self0) {
    b2MotorJoint *self = (b2MotorJoint *)self0;
    int32 indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    int32 indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    b2Log("  b2MotorJointDef jd;\n");
    b2Log("  jd.bodyA = bodies[%d];\n", indexA);
    b2Log("  jd.bodyB = bodies[%d];\n", indexB);
    b2Log("  jd.collideConnected = bool(%d);\n", ((b2Joint *)self)->m_collideConnected);
    b2Log("  jd.linearOffset.Set(%.15lef, %.15lef);\n", self->m_linearOffset.x, self->m_linearOffset.y);
    b2Log("  jd.angularOffset = %.15lef;\n", self->m_angularOffset);
    b2Log("  jd.maxForce = %.15lef;\n", self->m_maxForce);
    b2Log("  jd.maxTorque = %.15lef;\n", self->m_maxTorque);
    b2Log("  jd.correctionFactor = %.15lef;\n", self->m_correctionFactor);
    b2Log("  joints[%d] = m_world->CreateJoint(&jd);\n", ((b2Joint *)self)->m_index);
}
static b2MotorJoint *b2MotorJoint_ctor(b2MotorJoint *self, b2MotorJointDef *def) {
    b2Joint_ctor((b2Joint *)self, ((b2JointDef *)def));
    ((b2Joint *)self)->vt = &b2MotorJoint_vt;
    self->m_linearOffset = def->linearOffset;
    self->m_angularOffset = def->angularOffset;
    b2Vec2_SetZero(&self->m_linearImpulse);
    self->m_angularImpulse = 0.0f;
    self->m_maxForce = def->maxForce;
    self->m_maxTorque = def->maxTorque;
    self->m_correctionFactor = def->correctionFactor;
    return self;
}
static void b2MotorJoint_InitVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2MotorJoint *self = (b2MotorJoint *)self0;
    self->m_indexA = (((b2Joint *)self)->m_bodyA)->m_islandIndex;
    self->m_indexB = (((b2Joint *)self)->m_bodyB)->m_islandIndex;
    self->m_localCenterA = (((b2Joint *)self)->m_bodyA)->m_sweep.localCenter;
    self->m_localCenterB = (((b2Joint *)self)->m_bodyB)->m_sweep.localCenter;
    self->m_invMassA = (((b2Joint *)self)->m_bodyA)->m_invMass;
    self->m_invMassB = (((b2Joint *)self)->m_bodyB)->m_invMass;
    self->m_invIA = (((b2Joint *)self)->m_bodyA)->m_invI;
    self->m_invIB = (((b2Joint *)self)->m_bodyB)->m_invI;
    b2Vec2 cA = data->positions[self->m_indexA].c;
    float32 aA = data->positions[self->m_indexA].a;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 cB = data->positions[self->m_indexB].c;
    float32 aB = data->positions[self->m_indexB].a;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    b2Rot qA = b2Rot_make_2(aA);
    b2Rot qB = b2Rot_make_2(aB);
    self->m_rA = b2Mul_5(qA, b2Vec2_neg(&self->m_localCenterA));
    self->m_rB = b2Mul_5(qB, b2Vec2_neg(&self->m_localCenterB));
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    b2Mat22 K;
    K.ex.x = mA + mB + iA * self->m_rA.y * self->m_rA.y + iB * self->m_rB.y * self->m_rB.y;
    K.ex.y = -iA * self->m_rA.x * self->m_rA.y - iB * self->m_rB.x * self->m_rB.y;
    K.ey.x = K.ex.y;
    K.ey.y = mA + mB + iA * self->m_rA.x * self->m_rA.x + iB * self->m_rB.x * self->m_rB.x;
    self->m_linearMass = b2Mat22_GetInverse(&K);
    self->m_angularMass = iA + iB;
    if (self->m_angularMass > 0.0f) {
        self->m_angularMass = 1.0f / self->m_angularMass;
    }
    self->m_linearError = b2_sub(b2_sub(b2_sub(b2_add(cB, self->m_rB), cA), self->m_rA), b2Mul_5(qA, self->m_linearOffset));
    self->m_angularError = aB - aA - self->m_angularOffset;
    if (data->step.warmStarting) {
        b2Vec2_mulby(&self->m_linearImpulse, data->step.dtRatio);
        self->m_angularImpulse *= data->step.dtRatio;
        b2Vec2 P = b2Vec2_make_2(self->m_linearImpulse.x, self->m_linearImpulse.y);
        b2Vec2_subfrom(&vA, b2_mul(mA, P));
        wA -= iA * (b2Cross(self->m_rA, P) + self->m_angularImpulse);
        b2Vec2_addto(&vB, b2_mul(mB, P));
        wB += iB * (b2Cross(self->m_rB, P) + self->m_angularImpulse);
    } else {
        b2Vec2_SetZero(&self->m_linearImpulse);
        self->m_angularImpulse = 0.0f;
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static void b2MotorJoint_SolveVelocityConstraints(b2Joint *self0, b2SolverData *data) {
    b2MotorJoint *self = (b2MotorJoint *)self0;
    b2Vec2 vA = data->velocities[self->m_indexA].v;
    float32 wA = data->velocities[self->m_indexA].w;
    b2Vec2 vB = data->velocities[self->m_indexB].v;
    float32 wB = data->velocities[self->m_indexB].w;
    float32 mA = self->m_invMassA;
    float32 mB = self->m_invMassB;
    float32 iA = self->m_invIA;
    float32 iB = self->m_invIB;
    float32 h = data->step.dt;
    float32 inv_h = data->step.inv_dt;
    {
        float32 Cdot = wB - wA + inv_h * self->m_correctionFactor * self->m_angularError;
        float32 impulse = -self->m_angularMass * Cdot;
        float32 oldImpulse = self->m_angularImpulse;
        float32 maxImpulse = h * self->m_maxTorque;
        self->m_angularImpulse = b2Clamp(self->m_angularImpulse + impulse, -maxImpulse, maxImpulse);
        impulse = self->m_angularImpulse - oldImpulse;
        wA -= iA * impulse;
        wB += iB * impulse;
    }
    {
        b2Vec2 Cdot = b2_add(b2_sub(b2_sub(b2_add(vB, b2Cross_3(wB, self->m_rB)), vA), b2Cross_3(wA, self->m_rA)), b2_mul(inv_h * self->m_correctionFactor, self->m_linearError));
        b2Vec2 impulse = b2Vec2_neg((b2Vec2[1]){b2Mul(self->m_linearMass, Cdot)});
        b2Vec2 oldImpulse = self->m_linearImpulse;
        b2Vec2_addto(&self->m_linearImpulse, impulse);
        float32 maxImpulse = h * self->m_maxForce;
        if (b2Vec2_LengthSquared(&self->m_linearImpulse) > maxImpulse * maxImpulse) {
            b2Vec2_Normalize(&self->m_linearImpulse);
            b2Vec2_mulby(&self->m_linearImpulse, maxImpulse);
        }
        impulse = b2_sub(self->m_linearImpulse, oldImpulse);
        b2Vec2_subfrom(&vA, b2_mul(mA, impulse));
        wA -= iA * b2Cross(self->m_rA, impulse);
        b2Vec2_addto(&vB, b2_mul(mB, impulse));
        wB += iB * b2Cross(self->m_rB, impulse);
    }
    data->velocities[self->m_indexA].v = vA;
    data->velocities[self->m_indexA].w = wA;
    data->velocities[self->m_indexB].v = vB;
    data->velocities[self->m_indexB].w = wB;
}
static bool b2MotorJoint_SolvePositionConstraints(b2Joint *self0, b2SolverData *data) {
    b2MotorJoint *self = (b2MotorJoint *)self0;
    ((void)((*data)));
    return true;
}
static void b2MotorJoint_dtor(b2Joint *self0) {
    b2MotorJoint *self = (b2MotorJoint *)self0;
}
static b2Island *b2Island_ctor(b2Island *self, int32 bodyCapacity, int32 contactCapacity, int32 jointCapacity, b2StackAllocator *allocator, b2ContactListener *listener) {
    self->m_bodyCapacity = bodyCapacity;
    self->m_contactCapacity = contactCapacity;
    self->m_jointCapacity = jointCapacity;
    self->m_bodyCount = 0;
    self->m_contactCount = 0;
    self->m_jointCount = 0;
    self->m_allocator = allocator;
    self->m_listener = listener;
    self->m_bodies = (b2Body **)(b2StackAllocator_Allocate(self->m_allocator, bodyCapacity * (int32)sizeof(b2Body *)));
    self->m_contacts = (b2Contact **)(b2StackAllocator_Allocate(self->m_allocator, contactCapacity * (int32)sizeof(b2Contact *)));
    self->m_joints = (b2Joint **)(b2StackAllocator_Allocate(self->m_allocator, jointCapacity * (int32)sizeof(b2Joint *)));
    self->m_velocities = (b2Velocity *)(b2StackAllocator_Allocate(self->m_allocator, self->m_bodyCapacity * (int32)sizeof(b2Velocity)));
    self->m_positions = (b2Position *)(b2StackAllocator_Allocate(self->m_allocator, self->m_bodyCapacity * (int32)sizeof(b2Position)));
    return self;
}
static void b2Island_dtor(b2Island *self) {
    b2StackAllocator_Free(self->m_allocator, self->m_positions);
    b2StackAllocator_Free(self->m_allocator, self->m_velocities);
    b2StackAllocator_Free(self->m_allocator, self->m_joints);
    b2StackAllocator_Free(self->m_allocator, self->m_contacts);
    b2StackAllocator_Free(self->m_allocator, self->m_bodies);
}
static void b2Island_Clear(b2Island *self) {
    self->m_bodyCount = 0;
    self->m_contactCount = 0;
    self->m_jointCount = 0;
}
static void b2Island_Solve(b2Island *self, b2Profile *profile, b2TimeStep *step, b2Vec2 gravity, bool allowSleep) {
    b2Timer timer;
    float32 h = step->dt;
    for (int32 i = 0; i < self->m_bodyCount; ++i) {
        b2Body *b = self->m_bodies[i];
        b2Vec2 c = b->m_sweep.c;
        float32 a = b->m_sweep.a;
        b2Vec2 v = b->m_linearVelocity;
        float32 w = b->m_angularVelocity;
        b->m_sweep.c0 = b->m_sweep.c;
        b->m_sweep.a0 = b->m_sweep.a;
        if (b->m_type == b2_dynamicBody) {
            b2Vec2_addto(&v, b2_mul(h, (b2_add(b2_mul(b->m_gravityScale, gravity), b2_mul(b->m_invMass, b->m_force)))));
            w += h * b->m_invI * b->m_torque;
            b2Vec2_mulby(&v, 1.0f / (1.0f + h * b->m_linearDamping));
            w *= 1.0f / (1.0f + h * b->m_angularDamping);
        }
        self->m_positions[i].c = c;
        self->m_positions[i].a = a;
        self->m_velocities[i].v = v;
        self->m_velocities[i].w = w;
    }
    b2Timer_Reset(&timer);
    b2SolverData solverData;
    solverData.step = (*step);
    solverData.positions = self->m_positions;
    solverData.velocities = self->m_velocities;
    b2ContactSolverDef contactSolverDef;
    contactSolverDef.step = (*step);
    contactSolverDef.contacts = self->m_contacts;
    contactSolverDef.count = self->m_contactCount;
    contactSolverDef.positions = self->m_positions;
    contactSolverDef.velocities = self->m_velocities;
    contactSolverDef.allocator = self->m_allocator;
    b2ContactSolver contactSolver;
    b2ContactSolver_ctor(&contactSolver, &contactSolverDef);
    b2ContactSolver_InitializeVelocityConstraints(&contactSolver);
    if (step->warmStarting) {
        b2ContactSolver_WarmStart(&contactSolver);
    }
    for (int32 i = 0; i < self->m_jointCount; ++i) {
        self->m_joints[i]->vt->InitVelocityConstraints(self->m_joints[i], &solverData);
    }
    profile->solveInit = b2Timer_GetMilliseconds(&timer);
    b2Timer_Reset(&timer);
    for (int32 i = 0; i < step->velocityIterations; ++i) {
        for (int32 j = 0; j < self->m_jointCount; ++j) {
            self->m_joints[j]->vt->SolveVelocityConstraints(self->m_joints[j], &solverData);
        }
        b2ContactSolver_SolveVelocityConstraints(&contactSolver);
    }
    b2ContactSolver_StoreImpulses(&contactSolver);
    profile->solveVelocity = b2Timer_GetMilliseconds(&timer);
    for (int32 i = 0; i < self->m_bodyCount; ++i) {
        b2Vec2 c = self->m_positions[i].c;
        float32 a = self->m_positions[i].a;
        b2Vec2 v = self->m_velocities[i].v;
        float32 w = self->m_velocities[i].w;
        b2Vec2 translation = b2_mul(h, v);
        if (b2Dot(translation, translation) > (2.0f * 2.0f)) {
            float32 ratio = 2.0f / b2Vec2_Length(&translation);
            b2Vec2_mulby(&v, ratio);
        }
        float32 rotation = h * w;
        if (rotation * rotation > ((0.5f * 3.14159274f) * (0.5f * 3.14159274f))) {
            float32 ratio = (0.5f * 3.14159274f) / b2Abs(rotation);
            w *= ratio;
        }
        b2Vec2_addto(&c, b2_mul(h, v));
        a += h * w;
        self->m_positions[i].c = c;
        self->m_positions[i].a = a;
        self->m_velocities[i].v = v;
        self->m_velocities[i].w = w;
    }
    b2Timer_Reset(&timer);
    bool positionSolved = false;
    for (int32 i = 0; i < step->positionIterations; ++i) {
        bool contactsOkay = b2ContactSolver_SolvePositionConstraints(&contactSolver);
        bool jointsOkay = true;
        for (int32 i = 0; i < self->m_jointCount; ++i) {
            bool jointOkay = self->m_joints[i]->vt->SolvePositionConstraints(self->m_joints[i], &solverData);
            jointsOkay = jointsOkay && jointOkay;
        }
        if (contactsOkay && jointsOkay) {
            positionSolved = true;
            break;
        }
    }
    for (int32 i = 0; i < self->m_bodyCount; ++i) {
        b2Body *body = self->m_bodies[i];
        body->m_sweep.c = self->m_positions[i].c;
        body->m_sweep.a = self->m_positions[i].a;
        body->m_linearVelocity = self->m_velocities[i].v;
        body->m_angularVelocity = self->m_velocities[i].w;
        b2Body_SynchronizeTransform(body);
    }
    profile->solvePosition = b2Timer_GetMilliseconds(&timer);
    b2Island_Report(self, contactSolver.m_velocityConstraints);
    if (allowSleep) {
        float32 minSleepTime = 3.40282347E+38f;
        float32 linTolSqr = 0.00999999977f * 0.00999999977f;
        float32 angTolSqr = (2.0f / 180.0f * 3.14159274f) * (2.0f / 180.0f * 3.14159274f);
        for (int32 i = 0; i < self->m_bodyCount; ++i) {
            b2Body *b = self->m_bodies[i];
            if (b2Body_GetType(b) == b2_staticBody) {
                continue;
            }
            if ((b->m_flags & b2Body_e_autoSleepFlag) == 0 || b->m_angularVelocity * b->m_angularVelocity > angTolSqr || b2Dot(b->m_linearVelocity, b->m_linearVelocity) > linTolSqr) {
                b->m_sleepTime = 0.0f;
                minSleepTime = 0.0f;
            } else {
                b->m_sleepTime += h;
                minSleepTime = b2Min(minSleepTime, b->m_sleepTime);
            }
        }
        if (minSleepTime >= 0.5f && positionSolved) {
            for (int32 i = 0; i < self->m_bodyCount; ++i) {
                b2Body *b = self->m_bodies[i];
                b2Body_SetAwake(b, false);
            }
        }
    }
    b2ContactSolver_dtor(&contactSolver);
}
static void b2Island_SolveTOI(b2Island *self, b2TimeStep *subStep, int32 toiIndexA, int32 toiIndexB) {
    b2Assert((toiIndexA < self->m_bodyCount));
    b2Assert((toiIndexB < self->m_bodyCount));
    for (int32 i = 0; i < self->m_bodyCount; ++i) {
        b2Body *b = self->m_bodies[i];
        self->m_positions[i].c = b->m_sweep.c;
        self->m_positions[i].a = b->m_sweep.a;
        self->m_velocities[i].v = b->m_linearVelocity;
        self->m_velocities[i].w = b->m_angularVelocity;
    }
    b2ContactSolverDef contactSolverDef;
    contactSolverDef.contacts = self->m_contacts;
    contactSolverDef.count = self->m_contactCount;
    contactSolverDef.allocator = self->m_allocator;
    contactSolverDef.step = (*subStep);
    contactSolverDef.positions = self->m_positions;
    contactSolverDef.velocities = self->m_velocities;
    b2ContactSolver contactSolver;
    b2ContactSolver_ctor(&contactSolver, &contactSolverDef);
    for (int32 i = 0; i < subStep->positionIterations; ++i) {
        bool contactsOkay = b2ContactSolver_SolveTOIPositionConstraints(&contactSolver, toiIndexA, toiIndexB);
        if (contactsOkay) {
            break;
        }
    }
    self->m_bodies[toiIndexA]->m_sweep.c0 = self->m_positions[toiIndexA].c;
    self->m_bodies[toiIndexA]->m_sweep.a0 = self->m_positions[toiIndexA].a;
    self->m_bodies[toiIndexB]->m_sweep.c0 = self->m_positions[toiIndexB].c;
    self->m_bodies[toiIndexB]->m_sweep.a0 = self->m_positions[toiIndexB].a;
    b2ContactSolver_InitializeVelocityConstraints(&contactSolver);
    for (int32 i = 0; i < subStep->velocityIterations; ++i) {
        b2ContactSolver_SolveVelocityConstraints(&contactSolver);
    }
    float32 h = subStep->dt;
    for (int32 i = 0; i < self->m_bodyCount; ++i) {
        b2Vec2 c = self->m_positions[i].c;
        float32 a = self->m_positions[i].a;
        b2Vec2 v = self->m_velocities[i].v;
        float32 w = self->m_velocities[i].w;
        b2Vec2 translation = b2_mul(h, v);
        if (b2Dot(translation, translation) > (2.0f * 2.0f)) {
            float32 ratio = 2.0f / b2Vec2_Length(&translation);
            b2Vec2_mulby(&v, ratio);
        }
        float32 rotation = h * w;
        if (rotation * rotation > ((0.5f * 3.14159274f) * (0.5f * 3.14159274f))) {
            float32 ratio = (0.5f * 3.14159274f) / b2Abs(rotation);
            w *= ratio;
        }
        b2Vec2_addto(&c, b2_mul(h, v));
        a += h * w;
        self->m_positions[i].c = c;
        self->m_positions[i].a = a;
        self->m_velocities[i].v = v;
        self->m_velocities[i].w = w;
        b2Body *body = self->m_bodies[i];
        body->m_sweep.c = c;
        body->m_sweep.a = a;
        body->m_linearVelocity = v;
        body->m_angularVelocity = w;
        b2Body_SynchronizeTransform(body);
    }
    b2Island_Report(self, contactSolver.m_velocityConstraints);
    b2ContactSolver_dtor(&contactSolver);
}
static void b2Island_Add(b2Island *self, b2Body *body) {
    b2Assert((self->m_bodyCount < self->m_bodyCapacity));
    body->m_islandIndex = self->m_bodyCount;
    self->m_bodies[self->m_bodyCount] = body;
    ++self->m_bodyCount;
}
static void b2Island_Add_2(b2Island *self, b2Contact *contact) {
    b2Assert((self->m_contactCount < self->m_contactCapacity));
    self->m_contacts[self->m_contactCount++] = contact;
}
static void b2Island_Add_3(b2Island *self, b2Joint *joint) {
    b2Assert((self->m_jointCount < self->m_jointCapacity));
    self->m_joints[self->m_jointCount++] = joint;
}
static void b2Island_Report(b2Island *self, b2ContactVelocityConstraint *constraints) {
    if (self->m_listener == NULL) {
        return;
    }
    for (int32 i = 0; i < self->m_contactCount; ++i) {
        b2Contact *c = self->m_contacts[i];
        b2ContactVelocityConstraint *vc = constraints + i;
        b2ContactImpulse impulse;
        impulse.count = vc->pointCount;
        for (int32 j = 0; j < vc->pointCount; ++j) {
            impulse.normalImpulses[j] = vc->points[j].normalImpulse;
            impulse.tangentImpulses[j] = vc->points[j].tangentImpulse;
        }
        self->m_listener->vt->PostSolve(self->m_listener, c, &impulse);
    }
}
static bool b2WorldQueryWrapper_QueryCallback(b2WorldQueryWrapper *self, int32 proxyId) {
    b2FixtureProxy *proxy = (b2FixtureProxy *)(b2BroadPhase_GetUserData(self->broadPhase, proxyId));
    return self->callback->vt->ReportFixture(self->callback, proxy->fixture);
}
static float32 b2WorldRayCastWrapper_RayCastCallback(b2WorldRayCastWrapper *self, b2RayCastInput input, int32 proxyId) {
    void *userData = b2BroadPhase_GetUserData(self->broadPhase, proxyId);
    b2FixtureProxy *proxy = (b2FixtureProxy *)userData;
    b2Fixture *fixture = proxy->fixture;
    int32 index = proxy->childIndex;
    b2RayCastOutput output;
    bool hit = b2Fixture_RayCast(fixture, &output, input, index);
    if (hit) {
        float32 fraction = output.fraction;
        b2Vec2 point = b2_add(b2_mul((1.0f - fraction), input.p1), b2_mul(fraction, input.p2));
        return self->callback->vt->ReportFixture(self->callback, fixture, point, output.normal, fraction);
    }
    return input.maxFraction;
}
