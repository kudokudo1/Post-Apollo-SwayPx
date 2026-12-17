#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wayland-server-protocol.h>
#include "sway/stage_director_company_pre_admission.h"
#ifdef SD_COMPANY_STOCK_SCENE_WITNESS
#include "test_company_pre_admission_stock_scene.h"
#endif

/* Real private Unix peers, libwayland resources and Linux pidfd; synthetic
 * compositor seat/renderer observations. No XDG map, SceneFX or hardware. */
static const struct wl_interface fixture_role = {"company_fixture_role", 1, 0, NULL, 0, NULL};

int main(void) {
    assert(getuid() != 0 && getuid() == geteuid());
    char dir[] = "/tmp/company-admission-XXXXXX";
    assert(mkdtemp(dir));
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    int n = snprintf(address.sun_path, sizeof(address.sun_path), "%s/actor", dir);
    assert(n > 0 && n < (int)sizeof(address.sun_path));
    const int listener = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    assert(listener >= 0 && bind(listener, (struct sockaddr *)&address, sizeof(address)) == 0);
    assert(listen(listener, 1) == 0);
    int retire[2];
    assert(pipe(retire) == 0);
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        close(retire[1]);
        close(listener);
        int client = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (client < 0 || connect(client, (struct sockaddr *)&address, sizeof(address))) _exit(2);
        char byte;
        if (read(retire[0], &byte, 1) != 1) _exit(3);
        close(client);
        _exit(0);
    }
    close(retire[0]);
    int fd = accept4(listener, NULL, NULL, SOCK_CLOEXEC);
    assert(fd >= 0);
    close(listener);
    assert(unlink(address.sun_path) == 0 && rmdir(dir) == 0);
    int peer[2], neighbor_peer[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, peer) == 0);
    assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, neighbor_peer) == 0);
    struct wl_display *display = wl_display_create();
    assert(display);
    struct wl_event_loop *loop = wl_display_get_event_loop(display);
    struct wl_client *host_client = wl_client_create(display, peer[0]);
    struct wl_client *actor_client = wl_client_create(display, fd);
    struct wl_client *foreign = wl_client_create(display, neighbor_peer[0]);
    assert(host_client && actor_client && foreign);
    struct wl_resource *own_role = wl_resource_create(host_client, &fixture_role, 1, 0);
    struct wl_resource *host = wl_resource_create(host_client, &wl_surface_interface, 1, 0);
    struct wl_resource *actor = wl_resource_create(actor_client, &wl_surface_interface, 1, 0);
    struct wl_resource *replacement = wl_resource_create(actor_client, &wl_surface_interface, 1, 0);
    struct wl_resource *neighbor = wl_resource_create(foreign, &wl_surface_interface, 1, 0);
    assert(own_role && host && actor && neighbor && replacement);

    struct stage_director_process_identity hp = {0}, ap = {0};
    assert(stage_director_read_linux_process(getpid(), &hp, NULL));
    assert(stage_director_read_linux_process(pid, &ap, NULL));
    struct stage_director_company_actor_pair_evidence e = {
        .selected_native_company_host = true, .kernel_pidfd_actor_candidate = true,
        .host = {.state = SD_COMPANY_NATIVE_CANDIDATE_ONLY, .candidate = true,
            .native_layer_ref = 1, .native_layer_role_ref = (uintptr_t)own_role,
            .native_surface_ref = (uintptr_t)host, .native_client_ref = (uintptr_t)host_client,
            .native_output_ref = 2, .pid = hp.pid, .uid = hp.uid, .start_ticks = hp.start_time_ticks,
            .host_global = {100, 40, 1000, 700}, .output_global = {0,0,1920,1080}},
        .actor = {.state = SD_COMPANY_NATIVE_CANDIDATE_ONLY, .candidate = true,
            .native_view_ref = 3, .native_root_surface_ref = (uintptr_t)actor,
            .native_client_ref = (uintptr_t)actor_client, .pid = ap.pid, .uid = ap.uid,
            .start_ticks = ap.start_time_ticks, .root_global = {30,50,620,420}},
        .intent = {.present = true, .selection_epoch = 8, .sequence = 2,
            .observed_boot_ticks = ap.start_time_ticks, .host_revision = 9,
            .native_host_client_ref = (uintptr_t)host_client, .mode = 0},
        .viewport = {.candidate_only = true, .selection_epoch = 8, .intent_sequence = 2,
            .host_revision = 9, .native_host_client_ref = (uintptr_t)host_client,
            .frame_in_host = {12,9,976,679}, .map_in_frame = {200,110,650,450},
            .map_in_host = {212,119,650,450}},
        .lineage = {.status = SD_COMPANY_LINEAGE_CANDIDATE_ONLY, .direct_child_candidate = true},
        .executable = {.status = SD_COMPANY_EXE_CURRENT_INSTALL_INODE_CANDIDATE,
            .running_current_install_inode_candidate = true},
        .digest = {.status = SD_COMPANY_DIGEST_PIN_MATCH_CANDIDATE, .pinned_elf_hash_candidate = true},
    };
    const int pidfd = (int)syscall(SYS_pidfd_open, pid, 0);
    assert(pidfd >= 0);
    struct stage_director_company_birth_pidfd birth = {0};
    stage_director_company_birth_pidfd_init(&birth);
    assert(stage_director_company_birth_pidfd_record(&birth, pidfd, pid, &e.intent, &e.host,
        stage_director_read_linux_process, NULL).status == SD_COMPANY_BIRTH_HELD_CANDIDATE_ONLY);
    close(pidfd);

    struct stage_director_company_pre_admission s = {0};
    struct stage_director_company_pre_admission_seat seat = {
        .native_seat_ref = 5, .seat_generation = 7, .operator_choice_generation = 1,
    };
    assert(!stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,100));
    s.mode = SD_COMPANY_PRE_ADMISSION_PRIVATE_REHEARSAL;
#ifdef SD_COMPANY_STOCK_SCENE_WITNESS
    witness_stock_scene(&s,loop,own_role,host,actor,neighbor,&seat,&e,&birth);
#endif
    assert(!stage_director_company_pre_admission_begin(&s,loop,own_role,host,neighbor,&seat,&e,&birth,100));
    assert(!stage_director_company_pre_admission_begin(&s,loop,own_role,host,replacement,&seat,&e,&birth,100));
    struct stage_director_company_actor_pair_evidence unpinned = e;
    unpinned.digest.status = SD_COMPANY_DIGEST_UNPINNED;
    assert(!stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&unpinned,&birth,100));
    assert(!stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,5001));
    assert(stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,250));
    assert(stage_director_company_pre_admission_current(&s,&seat,&e,&birth));
    assert(!stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,250));
    assert(s.birth.fd != birth.fd);
    struct stage_director_company_pre_admission_seat old = seat;
    old.seat_generation++;
    assert(!stage_director_company_pre_admission_current(&s,&old,&e,&birth) && !s.active && s.birth.fd == -1);
    assert(!stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,100));

    seat.operator_choice_generation++;
    assert(stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,25));
    for (int i = 0; s.active && i < 4; ++i) assert(wl_event_loop_dispatch(loop, 40) >= 0);
    assert(!s.active && s.birth.fd == -1);
    seat.operator_choice_generation++;
    assert(stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,250));
    struct stage_director_company_actor_pair_evidence changed = e;
    changed.actor.root_global.x++;
    assert(!stage_director_company_pre_admission_current(&s,&seat,&changed,&birth) && !s.active);
    seat.operator_choice_generation++;
    assert(stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,250));
    stage_director_company_pre_admission_close(&s);
    assert(!stage_director_company_pre_admission_current(&s,&seat,&e,&birth));
    seat.operator_choice_generation++;
    assert(stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,250));
    struct stage_director_company_birth_pidfd revoked_source = {0};
    assert(!stage_director_company_pre_admission_current(&s,&seat,&e,&revoked_source));
    assert(!s.active && s.birth.fd == -1);
    seat.operator_choice_generation++;
    assert(stage_director_company_pre_admission_begin(&s,loop,own_role,host,actor,&seat,&e,&birth,250));
    wl_resource_destroy(actor);
    assert(!s.active && s.birth.fd == -1);
    e.actor.native_root_surface_ref = (uintptr_t)replacement;
    seat.operator_choice_generation++;
    assert(stage_director_company_pre_admission_begin(&s,loop,own_role,host,replacement,&seat,&e,&birth,250));
    assert(write(retire[1], "x", 1) == 1);
    close(retire[1]);
    int status;
    assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    for (int i = 0; s.active && i < 4; ++i) assert(wl_event_loop_dispatch(loop, 40) >= 0);
    assert(!s.active && s.birth.fd == -1);
    stage_director_company_pre_admission_close(&s);
    stage_director_company_birth_pidfd_revoke(&birth);
    wl_display_destroy_clients(display);
    wl_display_destroy(display);
    close(peer[1]);
    close(neighbor_peer[1]);
    puts("COMPANY_PRE_ADMISSION_PRIVATE_NATIVE_PASS");
    return 0;
}
