/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/xdp.h>

static unsigned char area[1024];
static struct xdp_rxq_info rxq;
static struct xdp_buff buf;
static struct xdp_frame frame;

int k3_net_xdp(void);
int k3_net_xdp(void)
{
    struct skb_shared_info *info;

    xdp_init_buff(&buf, sizeof(area), &rxq);
    xdp_prepare_buff(&buf, area, 128, 51, false);
    if (buf.rxq != &rxq || !xdp_data_meta_unsupported(&buf) ||
        xdp_get_buff_len(&buf) != 51 || xdp_buff_has_frags(&buf)) return 1;
    xdp_prepare_buff(&buf, area, 128, 51, true);
    if (xdp_data_meta_unsupported(&buf) || buf.data_meta != area + 128) return 2;
    if (xdp_metalen_invalid(0) || xdp_metalen_invalid(252) ||
        !xdp_metalen_invalid(3) || !xdp_metalen_invalid(256)) return 3;
    info = xdp_get_shared_info_from_buff(&buf);
    if ((void *)info != area + sizeof(area) -
        SKB_DATA_ALIGN(sizeof(struct skb_shared_info))) return 4;
    info->xdp_frags_size = 99999;
    xdp_buff_set_frags_flag(&buf);
    xdp_buff_set_frag_pfmemalloc(&buf);
    xdp_buff_set_frag_unreadable(&buf);
    if (!xdp_buff_has_frags(&buf) || xdp_get_buff_len(&buf) != 100050) return 5;
    frame.flags = xdp_buff_get_skb_flags(&buf);
    frame.frame_sz = sizeof(area);
    frame.data = area + 128;
    frame.len = 51;
    frame.headroom = 128 - sizeof(frame);
    frame.metasize = 12;
    xdp_buff_clear_frags_flag(&buf);
    xdp_buff_clear_frags_flag(&buf);
    if (xdp_buff_has_frags(&buf) || xdp_get_buff_len(&buf) != 51 ||
        !(buf.flags & XDP_FLAGS_FRAGS_PF_MEMALLOC)) return 6;
    xdp_buff_clear_frag_pfmemalloc(&buf);
    if (buf.flags != XDP_FLAGS_FRAGS_UNREADABLE) return 7;
    xdp_reinit_buff(&buf);
    if (buf.flags || buf.rxq != &rxq || buf.frame_sz != sizeof(area)) return 8;
    xdp_convert_frame_to_buff(&frame, &buf);
    if (!xdp_frame_has_frags(&frame) || buf.flags != xdp_frame_get_skb_flags(&frame) ||
        buf.data_meta != area + 116 || buf.data_hard_start != area ||
        xdp_get_buff_len(&buf) != 100050) return 9;
    xdp_scrub_frame(&frame);
    return frame.data || frame.dev_rx ? 10 : 0;
}
