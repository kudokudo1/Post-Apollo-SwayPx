#include "sway/stage_director_cord_move.h"

static bool same_owner(struct sd_cord_owner a, struct sd_cord_owner b) {
	return a.actor == b.actor && a.actor_surface == b.actor_surface &&
		a.lead_surface == b.lead_surface && a.peer == b.peer &&
		a.output == b.output && a.gesture == b.gesture &&
		a.actor_epoch == b.actor_epoch && a.lead_epoch == b.lead_epoch &&
		a.mate_revision == b.mate_revision;
}

static bool valid_owner(struct sd_cord_owner a) {
	return a.actor && a.actor_surface && a.lead_surface && a.peer &&
		a.output && a.gesture && a.actor_epoch && a.lead_epoch &&
		a.mate_revision && a.actor_surface != a.lead_surface;
}

static bool same_rect(struct sd_cord_rect a, struct sd_cord_rect b) {
	return a.x == b.x && a.y == b.y && a.width == b.width &&
		a.height == b.height;
}

static bool inside(struct sd_cord_rect r, struct sd_cord_rect extent) {
	return r.width > 0 && r.height > 0 && extent.width > 0 &&
		extent.height > 0 && r.x >= extent.x && r.y >= extent.y &&
		(int64_t)r.x + r.width <= (int64_t)extent.x + extent.width &&
		(int64_t)r.y + r.height <= (int64_t)extent.y + extent.height;
}

bool sd_cord_arm(struct sd_cord_move *m, struct sd_cord_owner owner,
		struct sd_cord_rect extent, struct sd_cord_rect shown) {
	if (!m || m->phase != SD_CORD_IDLE || !valid_owner(owner) ||
			owner.gesture <= m->last_gesture || !inside(shown, extent)) {
		return false;
	}
	*m = (struct sd_cord_move){
		.phase = SD_CORD_READY, .last_gesture = owner.gesture,
		.output_extent = extent, .shown = shown, .pending.owner = owner,
	};
	return true;
}

bool sd_cord_propose(struct sd_cord_move *m, struct sd_cord_owner owner,
		uint64_t serial, struct sd_cord_rect from, struct sd_cord_rect to) {
	if (!m || m->phase < SD_CORD_READY || m->phase > SD_CORD_STAGED || m->released ||
			!same_owner(m->pending.owner, owner) || serial <= m->pending.serial ||
			!same_rect(m->shown, from) || from.width != to.width ||
			from.height != to.height || !inside(to, m->output_extent)) {
		return false;
	}
	// A newer pointer pose, including the original pose during reversal,
	// retires the old buffer/target. It never paints on this action.
	m->pending = (struct sd_cord_frame){
		.owner = owner, .serial = serial, .from = from, .to = to,
	};
	m->phase = SD_CORD_PROPOSED;
	return true;
}

bool sd_cord_stage(struct sd_cord_move *m, struct sd_cord_frame frame) {
	if (!m || m->phase != SD_CORD_PROPOSED || !frame.buffer ||
			!same_owner(m->pending.owner, frame.owner) ||
			m->pending.serial != frame.serial ||
			!same_rect(m->pending.from, frame.from) ||
			!same_rect(m->pending.to, frame.to)) {
		return false;
	}
	m->pending.buffer = frame.buffer;
	m->phase = SD_CORD_STAGED;
	return true;
}

bool sd_cord_commit(struct sd_cord_move *m, struct sd_cord_owner current,
		uint64_t serial, struct sd_cord_rect actual_shown,
		sd_cord_install install, void *ctx) {
	if (!m || m->phase != SD_CORD_STAGED || !install ||
			serial != m->pending.serial ||
			!same_owner(m->pending.owner, current) ||
			!same_rect(m->shown, actual_shown)) {
		return false;
	}
	m->phase = SD_CORD_APPLYING;
	bool installed = install(ctx, &m->pending);
	if (installed) {
		m->shown = m->pending.to;
	}
	// No retry without another fresh proposal and buffer.
	m->pending.buffer = 0;
	m->phase = SD_CORD_READY;
	if (m->released) {
		(void)sd_cord_revoke(m, current);
	}
	return installed;
}

bool sd_cord_release(struct sd_cord_move *m, struct sd_cord_owner owner) {
	if (!m || m->phase < SD_CORD_READY || m->phase > SD_CORD_STAGED ||
			m->released || !same_owner(m->pending.owner, owner)) {
		return false;
	}
	if (m->phase == SD_CORD_READY) {
		return sd_cord_revoke(m, owner);
	}
	// Permit the last already proposed pose to settle, but never propose a
	// new pose from the released pointer. Owner timeout may revoke it.
	m->released = true;
	return true;
}

bool sd_cord_revoke(struct sd_cord_move *m, struct sd_cord_owner owner) {
	if (!m || m->phase == SD_CORD_IDLE || m->phase == SD_CORD_APPLYING ||
			!same_owner(m->pending.owner, owner)) {
		return false;
	}
	uint64_t tombstone = m->last_gesture;
	*m = (struct sd_cord_move){.last_gesture = tombstone};
	return true;
}
