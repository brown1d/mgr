// Read kernel statistics through the platform's unprivileged interfaces.
#include <ifaddrs.h>
#include <net/if.h>
#include <stdint.h>
#include <signal.h>
#ifdef __APPLE__
#include <net/if_dl.h>
#include <mach/mach.h>
#else
#include <linux/if_link.h>
#endif
#include "client.h"

static volatile sig_atomic_t stopping;
static void stop(int sig) {
    (void)sig;
    stopping = 1;
}
static int sample(int network, uint64_t *a, uint64_t *b) {
    if (network) {
        struct ifaddrs *list;
        if (getifaddrs(&list))
            return -1;
        *a = *b = 0;
        for (struct ifaddrs *p = list; p; p = p->ifa_next) {
            if (!p->ifa_addr || !p->ifa_data || (p->ifa_flags & IFF_LOOPBACK))
                continue;
#ifdef __APPLE__
            if (p->ifa_addr->sa_family != AF_LINK)
                continue;
            const struct if_data *d = p->ifa_data;
            *a += d->ifi_ibytes;
            *b += d->ifi_obytes;
#else
            if (p->ifa_addr->sa_family != AF_PACKET)
                continue;
            const struct rtnl_link_stats *d = p->ifa_data;
            *a += d->rx_bytes;
            *b += d->tx_bytes;
#endif
        }
        freeifaddrs(list);
        return 0;
    }
#ifdef __APPLE__
    host_cpu_load_info_data_t cpu;
    mach_msg_type_number_t n = HOST_CPU_LOAD_INFO_COUNT;
    mach_port_t host = mach_host_self();
    int rc = host_statistics(host, HOST_CPU_LOAD_INFO, (host_info_t)&cpu, &n);
    mach_port_deallocate(mach_task_self(), host);
    if (rc != KERN_SUCCESS)
        return -1;
    *a = (uint64_t)cpu.cpu_ticks[CPU_STATE_USER] + cpu.cpu_ticks[CPU_STATE_NICE] +
         cpu.cpu_ticks[CPU_STATE_SYSTEM];
    *b = cpu.cpu_ticks[CPU_STATE_IDLE];
#else
    FILE *f = fopen("/proc/stat", "r");
    if (!f)
        return -1;
    unsigned long long u, n, s, idle, wait, irq, soft, steal;
    int rc = fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &u, &n, &s, &idle, &wait,
                    &irq, &soft, &steal);
    fclose(f);
    if (rc != 8)
        return -1;
    *a = u + n + s + irq + soft + steal;
    *b = idle + wait;
#endif
    return 0;
}
int main(int argc, char **argv) {
    const char *name = strrchr(argv[0], '/');
    name = name ? name + 1 : argv[0];
    int net = !strcmp(name, "ether"), once = argc == 2 && !strcmp(argv[1], "--once");
    if (argc > 1 && !once)
        return 2;
    uint64_t a, b;
    if (sample(net, &a, &b))
        return 1;
    if (once) {
        printf("%llu %llu\n", (unsigned long long)a, (unsigned long long)b);
        return 0;
    }
    if (!is_mgr_term() || m_setup(M_FLUSH) & M_DEBUG)
        return 1;
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    double values[100] = {0};
    m_push(P_FLAGS | P_CURSOR | P_BITOP | P_WINDOW);
    m_func(12);
    int rc = 0;
    while (!stopping) {
        sleep(1);
        uint64_t c, d;
        if (sample(net, &c, &d)) {
            rc = 1;
            break;
        }
        double x = c >= a ? c - a : 0, y = d >= b ? d - b : 0;
        a = c;
        b = d;
        memmove(values, values + 1, sizeof(values) - sizeof(double));
        values[99] = net ? (x + y) / 1024 : (x + y ? 100 * x / (x + y) : 0);
        double peak = net ? 1 : 100;
        for (int i = 0; i < 100; i++)
            if (values[i] > peak)
                peak = values[i];
        m_clear();
        fprintf(m_termout, net ? "Network %.1f KiB/s" : "CPU %.1f%%", values[99]);
        for (int i = 0; i < 100; i++)
            if (values[i] > 0) {
                int top = 999 - (int)(values[i] * 860 / peak);
                m_line(i * 10, 999, i * 10, top);
            }
    }
    m_pop();
    m_flush();
    return rc;
}
