#pragma once 

#include <thread>
#include <pthread.h>
#include "hce/core.h"

namespace bw { 

struct hce {
    enum struct domain : uint8_t {
        // default, the default scheduler. Don't put a dedicated domain here or 
        // hce::schedule() may throw things on it when called from an
        // unexpected place. Keeping this one separated allows for better
        // performance if hce::modules get imported.
        def, 
        sim, // simulation 
        ui,  // display 
        DEDICATED_DOMAIN_SIZE, // beyond this point work is scheduled in parallel
        net = DEDICATED_DOMAIN_SIZE, // network
        SIZE
    };

    static constexpr const uint8_t dedicated_domain_size = static_cast<const uint8_t>(domain::DEDICATED_DOMAIN_SIZE);
    static constexpr const uint8_t domain_size = static_cast<const uint8_t>(domain::SIZE);

    static std::unique_ptr<bw::hce> initialize() {
        std::unique_ptr<bw::hce> ctx(new bw::hce);

        // disable most messages
        const int loglevel = -1;

        hce::lifecycle::config cfg;

        // logging 
        {
            cfg.log.loglevel = loglevel;
        }

        // alloc 
        {
            // give decent max headroom
            cfg.alloc.pool_allocator_default_block_limit = 128;
        }

        // global 
        {
            auto& gbl = cfg.sch.global_config;
            gbl.loglevel = loglevel;
            gbl.priority = 0;
            gbl.policy = SCHED_OTHER;
            gbl.reusable_coroutine_handle_limit = 1024; // give lots of headroom
        }

        // threadpool
        {
            // normalize scheduler configs
            cfg.tp.worker_config = cfg.sch.global_config;
            cfg.tp.count = std::thread::hardware_concurrency();
        }

        // blocking 
        {
            // be a little generous here, granting one cache-able worker per 
            // dedicated domain
            cfg.reusable_block_worker_cache_size = context::dedicated_domain_size;
        }

        // network 
        {
            // assume that network throughput is always going to be low enough 
            // that we don't need to pay the extra context switching cost
            cfg.net.thread_count = 1;
        }

        ctx->lf = hce::initialize(cfg);

        // associate dedicated domains with a particular threadpool scheduler
        {
            const auto& tpwkrs = hce::service<hce::threadpool>::get().schedulers();

            uint8_t tpi = 0;

            for(uint8_t i=0; i < dedicated_domain_size; ++i) {
                domain_schedulers[i] = tpwkrs[tpi].get();

                // rotate the threadpool index to distribute cores evenly
                // across all domains
                if(tpi == tpwkrs.size() - 1) {
                    tpi = 0;
                } else {
                    ++tpi;
                }
            }
        }

        return ctx;
    }

    static bw::hce& get() {
        return *hce::tl_hce();
    }

    hce::scheduler& scheduler(domain d) {
        auto i = (uint8_t)d;
        
        if(i>=dedicated_domain_size) {
            // select the lightest threadpool scheduler for a non-dedicated 
            // domain
            return hce::threadpool::lightest();
        } else {
            // select tagged scheduler for the given domain
            return domain_schedulers[(uint8_t)d];
        }
    }

    std::unique_ptr<hce::lifecycle> lf;
    std::vector<hce::scheduler*> domain_schedulers;

private:
    static bw::hce*& tl_hce() {
        thread_local bw::hce* p=nullptr;
        return p;
    }

    lifecycle() :
        domain_schedulers(dedicated_domain_size)
    { }
};

}

