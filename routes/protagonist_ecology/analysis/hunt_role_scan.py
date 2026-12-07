"""Measure whether protagonists keep consistent attack positions across prey.

Usage: python3 hunt_role_scan.py EPISODE_DIR [EPISODE_DIR...]
Outputs one JSON object per episode. Angles are degrees relative to the victim's
displacement direction: 0 is ahead/intercepting, +/-180 is behind/chasing.
"""
import bisect
import collections
import csv
import json
import math
import os
import statistics
import sys


def circular_mean(angles):
    x = sum(math.cos(math.radians(a)) for a in angles)
    y = sum(math.sin(math.radians(a)) for a in angles)
    return math.degrees(math.atan2(y, x)), math.hypot(x, y) / max(len(angles), 1)


def circular_diff(a, b):
    return abs((a - b + 180.0) % 360.0 - 180.0)


def load_victim_positions(path):
    positions = collections.defaultdict(dict)
    with open(path) as stream:
        for row in csv.DictReader(stream):
            if row.get('archetype_tag') == '1':
                positions[int(row['agent_id'])][float(row['time_seconds'])] = (
                    float(row['x']), float(row['y']))
    return positions, {agent: sorted(rows) for agent, rows in positions.items()}


def displacement_at(positions, times, victim, t):
    samples = positions.get(victim)
    sample_times = times.get(victim)
    if not samples or not sample_times or len(sample_times) < 2:
        return None
    index = bisect.bisect_left(sample_times, t)
    if index == 0:
        if sample_times[0] - t > 1.1:
            return None
        first, last = 0, 1
    elif index >= len(sample_times):
        if t - sample_times[-1] > 1.1:
            return None
        first, last = len(sample_times) - 2, len(sample_times) - 1
    else:
        first, last = index - 1, index
    t0, t1 = sample_times[first], sample_times[last]
    if t1 <= t0:
        return None
    x0, y0 = samples[t0]
    x1, y1 = samples[t1]
    return (x1 - x0) / (t1 - t0), (y1 - y0) / (t1 - t0)


def scan_episode(episode):
    combat_path = os.path.join(episode, 'combat_events.jsonl')
    trace_path = os.path.join(episode, 'agent_trace.csv')
    if not os.path.exists(combat_path) or not os.path.exists(trace_path):
        return None
    positions, times = load_victim_positions(trace_path)
    angles_by_actor = collections.defaultdict(lambda: collections.defaultdict(list))
    with open(combat_path) as stream:
        for line in stream:
            try:
                event = json.loads(line)
            except json.JSONDecodeError:
                continue
            if (event.get('type') != 'AgentAttacked'
                    or event.get('attacker_archetype') != 0
                    or event.get('victim_archetype') != 1
                    or event.get('attack_source') not in (None, 3)):
                continue
            victim = event['victim']
            velocity = displacement_at(positions, times, victim, float(event['time_seconds']))
            if velocity is None:
                continue
            vx, vy = velocity
            if math.hypot(vx, vy) < 0.05:
                continue
            dx = event['attacker_x'] - event['victim_x']
            dy = event['attacker_y'] - event['victim_y']
            angle = math.degrees(math.atan2(dx * vy - dy * vx, dx * vx + dy * vy))
            angles_by_actor[event['attacker']][victim].append(angle)

    means = collections.defaultdict(dict)
    within_resultants = collections.defaultdict(dict)
    hit_counts = collections.defaultdict(dict)
    for actor, by_victim in angles_by_actor.items():
        for victim, angles in by_victim.items():
            if len(angles) < 20:
                continue
            mean, resultant = circular_mean(angles)
            if resultant < 0.5:
                continue
            means[actor][victim] = mean
            within_resultants[actor][victim] = resultant
            hit_counts[actor][victim] = len(angles)

    strong_actors = []
    for actor, by_victim in means.items():
        if len(by_victim) < 2:
            continue
        total_hits = sum(hit_counts[actor].values())
        if total_hits < 50:
            continue
        angles = list(by_victim.values())
        _, cross_r = circular_mean(angles)
        within_r = statistics.mean(within_resultants[actor].values())
        if cross_r >= 0.8 and within_r >= 0.5:
            strong_actors.append({
                'agent': actor,
                'victims': len(by_victim),
                'hits': total_hits,
                'cross_victim_r': round(cross_r, 3),
                'within_event_r_mean': round(within_r, 3),
                'victim_mean_angles': [round(x, 1) for x in angles],
            })

    within_diffs = []
    for by_victim in means.values():
        victims = list(by_victim)
        for i, first in enumerate(victims):
            for second in victims[i + 1:]:
                within_diffs.append(circular_diff(by_victim[first], by_victim[second]))

    by_shared_victim = collections.defaultdict(list)
    for actor, by_victim in means.items():
        for victim, angle in by_victim.items():
            by_shared_victim[victim].append((actor, angle))
    between_diffs = []
    for actors in by_shared_victim.values():
        for i, (_, first) in enumerate(actors):
            for _, second in actors[i + 1:]:
                between_diffs.append(circular_diff(first, second))

    return {
        'episode': episode,
        'strong_role_actors': sorted(strong_actors, key=lambda x: -x['hits'])[:10],
        'strong_role_count': len(strong_actors),
        'within_actor_angle_diff_median': round(statistics.median(within_diffs), 2) if within_diffs else None,
        'between_actor_same_victim_angle_diff_median': round(statistics.median(between_diffs), 2) if between_diffs else None,
        'within_actor_pairs': len(within_diffs),
        'between_actor_pairs': len(between_diffs),
    }


for episode_dir in sys.argv[1:]:
    result = scan_episode(episode_dir)
    if result:
        print(json.dumps(result, ensure_ascii=False))
