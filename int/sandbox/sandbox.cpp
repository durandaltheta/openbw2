#include <exception>
#include <iostream>
#include "sandbox/sandbox.h"
#include "hce/core.hpp"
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

using namespace bwgame::ui;

hce::co<void> loop(play_ui& ui, int my_player, game_player& sim) {
    try {
        // Advance the simulation in real time at "fastest" (~42ms per logical
        // frame). state_functions::next_frame() is the core sim step — NOT
        // replay_functions::next_frame, which would replay an (empty) action buffer.
        const auto frame_time = std::chrono::milliseconds(42);
        auto last_frame = hce::chrono::now();

        // ui render job 
        hce::awt<void> ui_awt;

        // action draining functions
        action_state sim_action_st;
        action_functions sim_af(sim.st(), sim_action_st);

        // outgoing action data
        a_vector<uint8_t> outgoing;

        while(!ui.window_closed) {
            auto now = hce::chrono::now();
            
            if(ui_awt.valid()) {
                // join with the render from the previous cycle
                co_await std::move(ui_awt);
            }

            // algorithm which will be called on the sim domain scheduler
            int steps = 0;

            // swap the outgoing data
            outgoing = std::move(ui.outgoing);

            while(now - last_frame >= frame_time && steps < 8) {
                last_frame += frame_time;
                ++steps;
                /*
                 Input is serialized to command bytes (see bw_cmd), not applied 
                 directly, so drain and apply it before stepping — the native 
                 equivalent of the browser host's lockstep pump. Without this, 
                 orders would silently do nothing.
                 */
                if(!outgoing.empty()) {
                    apply_bw_commands(
                            sim_af, 
                            my_player, 
                            outgoing.data(), 
                            outgoing.size());
                    outgoing.clear();
                }

                // proceed in the simulation
                sim.next_frame();
            }

            // allow other work to continue rather than holding the thread 
            // by the simulation processing cycle followed by a big copy
            co_await hce::yield<void>();

            // copy the sim game state to the ui for rendering
            state_copier(sim.st(), ui.player.st())();

            // launch the render + camera/selection input job
            ui_awt = hce::schedule([](play_ui& ui) -> hce::co<void> { 
                try {
                    co_await hce::schedule(ui.update_co()); 
                } catch (const std::exception& e) {
                    // Catches all standard library exceptions and derived custom exceptions
                    std::stringstream ss;
                    ss << "bwgame::loop() ui.update Exception: " << e.what() << '\n';
                    fatal_error_str(ss.str());
                } catch (...) {
                    // Catches everything else (e.g., throw 42; or throw "error";)
                    std::stringstream ss;
                    ss << "bwgame::loop() ui.update Unknown non-standard exception caught\n";
                    fatal_error_str(ss.str());
                }
                co_return; 
            }(ui));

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
        fatal_error_str(ss.str());
    } catch (...) {
        // Catches everything else (e.g., throw 42; or throw "error";)
        std::stringstream ss;
        ss << "bwgame::loop() Unknown non-standard exception caught\n";
        fatal_error_str(ss.str());
    }

    co_return;
}

void run(play_ui& ui, int my_player, game_player& sim) {
    try {
        // hold onto the hce lifecycle memory
        std::unique_ptr<hce::lifecycle> lf;

        {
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
            lf = hce::initialize(cfg);
        }

        // Block this thread on the scheduled coroutine by allowing the returned 
        // awaitable to go out of scope.
        hce::schedule(loop(ui, my_player, sim));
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
