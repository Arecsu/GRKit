#ifndef GRKIT_ADJ_LAYOUT_H
#define GRKIT_ADJ_LAYOUT_H

/* The native strip here refers to a reviewed controller layout, not a
   firmware-version test. Stock callers do not use the extended members. */
typedef struct {
    u32 count, pitch, frames, icons;
} AdjLayout;

static AdjLayout adj_layout(u32 extended,u32 stock_frames,u32 stock_icons,
                            u32 extended_frames,u32 extended_icons)
{
    if(extended) return (AdjLayout){7U,52U,extended_frames,extended_icons};
    return (AdjLayout){5U,60U,stock_frames,stock_icons};
}

/* ADJ cell and selection geometry. The rightmost cell is anchored at x=665.
   The expanded toolbar uses 50-pixel cells, including a GRKit cell and one
   cell for each pinned module. Film mode uses the native strip. */
static u32 adj_cell_x(u32 native_count,u32 native_pitch,u32 expanded,u32 pins,u32 slot)
{
    u32 pitch=expanded ? 50U : native_pitch;
    u32 last=expanded ? native_count+pins : native_count-1U;
    return 665U-pitch*(last-slot);
}

/* A wrapped movement means GRKit belongs between the old and new slots.
   Compare the resulting indices; native navigation may skip disabled slots. */
static u32 adj_wrap_edge(u32 right,u32 left,u32 old,u32 next,u32 movie)
{
    if(movie==1) return 0;
    if(right && next<=old) return 2;
    if(left && next>=old) return 1;
    return 0;
}

#endif
