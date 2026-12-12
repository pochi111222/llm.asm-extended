#ifndef PHYSICAL_MEMORY_H
#define PHYSICAL_MEMORY_H
/* Physical addresses, not pointers. Caller serializes access. */
typedef unsigned long long pm_addr;
#define PM_PAGE 4096ULL
#define PM_CAP 4096
struct pm_range { pm_addr base, end; };
struct pm_state {
    struct pm_range free[PM_CAP], used[PM_CAP];
    unsigned nf, nu;
};
void pm_init(struct pm_state *s);
int pm_add(struct pm_state *s, pm_addr base, pm_addr end);
int pm_alloc(struct pm_state *s, pm_addr pages, pm_addr align, pm_addr *out);
/* Exclusive physical upper bound; same ownership rules as pm_alloc. */
int pm_alloc_below(struct pm_state *, pm_addr pages, pm_addr align, pm_addr limit, pm_addr *out);
/* Try the full request, then the largest available aligned chunk. On failure
 * output parameters and allocator state remain unchanged. */
int pm_alloc_up_to(struct pm_state *, pm_addr max_pages, pm_addr align, pm_addr *out, pm_addr *actual_pages);
struct pm_stats { pm_addr low_bytes, high_bytes, largest_bytes; unsigned free_extents, used_extents; };
void pm_get_stats(const struct pm_state *, struct pm_stats *);
int pm_release(struct pm_state *s, pm_addr base, pm_addr pages);
pm_addr pm_free_bytes(const struct pm_state *s);
#endif
