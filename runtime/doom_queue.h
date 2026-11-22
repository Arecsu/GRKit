#ifndef GRKIT_DOOM_QUEUE_H
#define GRKIT_DOOM_QUEUE_H
/* Audio driver has one active descriptor and one next descriptor. The app
   may stage one more block. The player lock serializes the app and the
   native completion notification. Indices are 1..3; zero means none. */
struct DoomQueue { unsigned active, next, staged; };

static inline unsigned doom_queue_free(const struct DoomQueue *q)
{
    if (q->active && (!q->next || q->staged)) return 0;
    for (unsigned i=1;i<=3;++i)
        if (i!=q->active && i!=q->next && i!=q->staged) return i;
    return 0;
}

static inline void doom_queue_clear(struct DoomQueue *q)
{
    q->active=q->next=q->staged=0;
}

/* Fill when no stream is active. Don't start until two blocks are ready. */
static inline unsigned doom_queue_prime(struct DoomQueue *q,unsigned slot)
{
    if(!q->active) {
        if(!q->staged) { q->staged=slot; return 0; }
        q->active=q->staged; q->next=slot; q->staged=0;
        return 1;
    }
    if(q->next) q->staged=slot;
    return 0;
}

/* The underlying driver has advanced its next descriptor before delivering
   this event. A missing staged block is an underrun: let the new active
   descriptor finish, then recover by priming two blocks again. */
static inline void doom_queue_complete(struct DoomQueue *q)
{
    q->active=q->next;
    q->next=q->active ? q->staged : 0;
    q->staged=0;
}
#endif
