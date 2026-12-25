#include <exception>
#include <iostream>
#include <vector>
#include "sandbox/sandbox.h"
#include "hce/core.hpp"
#include "hce/channel/buffered.hpp"
#include "hce/barrier.hpp"
#include "hce/chrono.hpp"
#include "hce/timer.hpp"

namespace bwgame {

// --- logging sinks required by ui/common.h ------------------------------
namespace ui {

void log_str(a_string str) {
	fwrite(str.data(), str.size(), 1, stdout);
	fflush(stdout);
}

void fatal_error_str(a_string str) {
	fprintf(stderr, "fatal error: %s\n", str.c_str());
	std::terminate();
}

}

struct hce_context {
    // The reason for domains is to generally avoid scheduling highly recurrent 
    // jobs on the default global scheduler. Other things may randomly schedule 
    // on the global, and always scheduling a different tagged thread limits 
    // random churn. 
    //
    // Non-dedicated domains need a scheduling strategy as well, but it may 
    // be round robin or even polling workers for scheduling load to find the 
    // lightest (more aggressive load balancing).
    enum struct domain_e : uint8_t {
        def, // default global scheduler
        sim, // simulation tagged thread
        ui,  // ui tagged thread
        DEDICATED_SIZE,
        parallel = DEDICATED_SIZE,  // aggressively parallel jobs
        net, // network driven work
        other, // anything else
        SIZE
    };

    static constexpr const uint8_t domain_dedicated_size =
        static_cast<const uint8_t>(domain_e::DEDICATED_SIZE);

    static constexpr const uint8_t domain_size =
        static_cast<const uint8_t>(domain_e::SIZE);

    static hce_context& get() {
        static hce_context ctx;
        return ctx;
    }

    void shutdown() {
        sim_outgoing_ch.close();
    }

    hce::scheduler& select_scheduler(domain_e d) {
        if((uint8_t)d < domain_dedicated_schedulers.size()) {
            return *domain_dedicated_schedulers[(uint8_t)d];
        } else {
            switch(d) {
                case hce_context::domain_e::parallel:
                    return select_scheduler_round_robin(
                            thread_local_round_robin_index());
                default:
                    return hce::threadpool::lightest();
            }
        }
    }

private:
    hce_context() : 
        domain_dedicated_schedulers(domain_dedicated_size),
        sim_outgoing_ch(1024), // give a solid buffer 
        ui_done_barr(2),
        sim_done_barr(2)
    { 
        // assign dedicated domain scheduler pointers with an even distribution 
        // across the threadpool
        {
            const auto& tpschs = hce::service<hce::threadpool>::get().schedulers();
            uint8_t tpi = 0;

            for(uint8_t i=0; i < domain_dedicated_schedulers.size(); ++i) {
                domain_dedicated_schedulers[i] = &select_scheduler_round_robin(tpi);
            }
        }
    }

    static hce::scheduler& select_scheduler_round_robin(uint8_t& idx) {
        auto& schs = hce::service<hce::threadpool>::get().schedulers();
        auto& sch = *schs[idx];

        ++idx;

        if(idx >= schs.size()) {
            // rotate back to 0
            idx = 0;
        }

        return sch;
    }

    static uint8_t& thread_local_round_robin_index() {
        thread_local uint8_t idx = 0;
        return idx;
    }

    std::unique_ptr<hce::lifecycle> lifecycle;
    std::vector<hce::scheduler*> domain_dedicated_schedulers;

public:
    hce::channel::buffered<a_vector<uint8_t>> sim_outgoing_ch;
    hce::barrier<> ui_done_barr;
    hce::barrier<> sim_done_barr;
};

hce::co<void> ui_co(play_ui& ui) {
    auto& ctx = hce_context::get();

    // Keep the OS/SDL event queue pumped on a short interval so a long
    // draw cannot cause the OS to drop clicks or keys. SDL_PollEvent only
    // sees events that PumpEvents has moved in; without this the only
    // pump is inside update_co, which can be blocked for tens of ms.
    auto pump = [](play_ui& ui) -> hce::co<void> {
        while(!ui.window_closed) {
            if(ui.wnd) { ui.wnd.pump_events(); }
            co_await hce::sleep(std::chrono::milliseconds(4));
        }

        co_return;
    };

    hce::awt<void> pump_awt;

    try {
        // ensure the pump awaitable occurs on the *same* thread as this coro
        pump_awt = hce::scheduler::local().schedule(pump(ui));
        uint8_t nop = 0;

        while(!ui.window_closed) {
            co_await ctx.sim_done_barr.arrive_and_wait();

            // send outgoing data to the simulation 
            if(ui.outgoing.size()) {
                if(co_await ctx.sim_outgoing_ch.send(ui.outgoing)) {
                    ui.outgoing.clear();
                } else {
                    co_return;
                }
            } 

            co_await hce::scheduler::local().schedule(ui.update_co());
            co_await ctx.ui_done_barr.arrive_and_wait();
        }
    } catch (const std::exception& e) {
        // Catches all standard library exceptions and derived custom exceptions
        std::stringstream ss;
        ss << "bwgame::loop() ui.update Exception: " << e.what() << '\n';
        ui::fatal_error_str(ss.str());
    } catch (...) {
        // Catches everything else (e.g., throw 42; or throw "error";)
        std::stringstream ss;
        ss << "bwgame::loop() ui.update Unknown non-standard exception caught\n";
        ui::fatal_error_str(ss.str());
    }

    ctx.shutdown();
    co_await std::move(pump_awt);
    co_return; 
}

// algorithm which will be called on the simulation domain scheduler
hce::co<void> sim_co(play_ui& ui, int my_player, game_player& sim) {
    try {
        auto& ctx = hce_context::get();

        // Advance the simulation in real time at "fastest" (~42ms per logical
        // frame). state_functions::next_frame() is the core sim step — NOT
        // replay_functions::next_frame, which would replay an (empty) action buffer.
        const auto frame_time = std::chrono::milliseconds(42);
        auto last_frame = hce::chrono::now();

        // do nothing standin
        uint8_t nop = 0;

        // ui render job 
        hce::awt<void> ui_awt;

        // action draining functions
        action_state sim_action_st;
        action_functions sim_af(sim.st(), sim_action_st);

        while(true) {
            auto now = hce::chrono::now();
            
            if(ui_awt.valid()) {
                // join with the render from the previous cycle
                co_await std::move(ui_awt);
            }

            int steps = 0;

            while(now - last_frame >= frame_time && steps < 8) {
                last_frame += frame_time;
                ++steps;

                /*
                 Input is serialized to command bytes (see bw_cmd), not applied 
                 directly, so drain and apply it before stepping — the native 
                 equivalent of the browser host's lockstep pump. Without this, 
                 orders would silently do nothing.
                 */
                
                // outgoing action data
                a_vector<uint8_t> outgoing;

                // consume outgoing data if it's available
                if(co_await ctx.sim_outgoing_ch.try_recv(outgoing) == 
                        hce::channel::result::closed) {
                    co_return;
                }

                if(!outgoing.empty()){
                    apply_bw_commands(
                            sim_af, 
                            my_player, 
                            outgoing.data(), 
                            outgoing.size());
                }

                // proceed in the simulation
                sim.next_frame();
            }

            // allow other work to continue rather than holding the thread 
            // by the simulation processing cycle followed by a big copy
            co_await hce::yield<void>();

            // copy the sim game state to the ui for rendering. Safe to do this 
            // because UI is blocked after we await ui_awt until we pass
            // something through the ui_done_barr.
            state_copier(sim.st(), ui.player.st())();

            // poke the ui coroutine awake
            co_await ctx.sim_done_barr.arrive_and_wait();

            // get a new awaitable for UI job being blocked
            ui_awt = ctx.ui_done_barr.arrive_and_wait();

            auto target = now + std::chrono::milliseconds(4);
            now = hce::chrono::now();

            // sleep only as long as necessary
            if(now < target) {
                co_await hce::sleep(target - now);
            }
        }
    } catch (const std::exception& e) {
        // Catches all standard library exceptions and derived custom exceptions
        std::stringstream ss;
        ss << "bwgame::loop() Exception: " << e.what() << '\n';
        ui::fatal_error_str(ss.str());
    } catch (...) {
        // Catches everything else (e.g., throw 42; or throw "error";)
        std::stringstream ss;
        ss << "bwgame::loop() Unknown non-standard exception caught\n";
        ui::fatal_error_str(ss.str());
    }

    co_return;
}

using namespace bwgame::ui;

std::unique_ptr<hce::lifecycle> hce_init() {
    // disable most hce log messages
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
        cfg.blk.reusable_block_worker_cache_size = 1;
    }

    // network 
    {
        // assume that network throughput is always going to be low enough 
        // that we don't need to pay the extra context switching cost
        cfg.net.thread_count = 1;
    }

    // start hce
    return hce::initialize(cfg);
}

void run(play_ui& ui, int my_player, game_player& sim) {
    try {
        auto& ctx = hce_context::get();

        // launch the simulation job on the simulation domain thread
        auto sim_awt = ctx.select_scheduler(hce_context::domain_e::sim).schedule(
                sim_co(ui, my_player, sim));

        // launch the render + camera/selection input job on the ui domain thread
        auto ui_awt = ctx.select_scheduler(hce_context::domain_e::ui).schedule(
                ui_co(ui));

        // blocks on awaitables going out of scope till the jobs finish
    } catch (const std::exception& e) {
        // Catches all standard library exceptions and derived custom exceptions
        std::stringstream ss;
        ss << "bwgame::run() Exception: " << e.what() << '\n';
        fatal_error_str(ss.str());
    } catch (...) {
        // Catches everything else (e.g., throw 42; or throw "error";)
        std::stringstream ss;
        ss << "bwgame::run() Unknown non-standard exception caught\n";
        fatal_error_str(ss.str());
    }
}

} // bwgame
