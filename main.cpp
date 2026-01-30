#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include <cassert>

using namespace std;

struct Submission {
    string problem;
    string status;
    int time;
};

struct ProblemStatus {
    bool solved = false;
    int first_AC_time = 0;
    int wrong_before_AC = 0;
    vector<pair<string, int>> frozen_submissions;  // status, time
};

struct Team {
    string name;
    int problem_count;
    vector<ProblemStatus> problems;
    vector<Submission> all_submissions;
    
    Team() : name(""), problem_count(0) {}
    Team(const string& n, int pc) : name(n), problem_count(pc) {
        problems.resize(pc);
    }
};

map<string, Team> teams;
vector<string> team_order;  // order of team creation for initial ranking
bool competition_started = false;
int duration_time = 0, problem_count = 0;
bool scoreboard_frozen = false;
vector<string> last_flush_ranking;

// Cached ranking keys for faster sort (used in SCROLL loop)
map<string, pair<pair<int, int>, vector<int>>> rank_cache;
bool rank_cache_valid = false;
bool use_cache = false;

int problem_id(char c) { return c - 'A'; }
char problem_char(int id) { return 'A' + id; }

bool is_accepted(const string& s) { return s == "Accepted"; }

// Get ranking key for a team (excluding frozen problems)
void get_ranking_data(const string& team_name, int& solved, int& penalty, vector<int>& solve_times) {
    const Team& t = teams[team_name];
    solved = 0;
    penalty = 0;
    solve_times.clear();
    for (int i = 0; i < t.problem_count; i++) {
        if (t.problems[i].solved) {
            solved++;
            penalty += 20 * t.problems[i].wrong_before_AC + t.problems[i].first_AC_time;
            solve_times.push_back(t.problems[i].first_AC_time);
        }
    }
    sort(solve_times.begin(), solve_times.end());
}

void update_team_cache(const string& team_name) {
    int solved, penalty;
    vector<int> st;
    get_ranking_data(team_name, solved, penalty, st);
    rank_cache[team_name] = {{solved, penalty}, st};
}

void update_rank_cache() {
    if (!rank_cache_valid) {
        rank_cache.clear();
        for (const auto& p : teams) {
            update_team_cache(p.first);
        }
        rank_cache_valid = true;
    }
}

bool team_rank_less_cached(const string& a, const string& b) {
    const auto& ka = rank_cache[a];
    const auto& kb = rank_cache[b];
    int sa = ka.first.first, pa = ka.first.second;
    int sb = kb.first.first, pb = kb.first.second;
    const auto& ta = ka.second, & tb = kb.second;
    if (sa != sb) return sa > sb;
    if (pa != pb) return pa < pb;
    for (int i = (int)ta.size() - 1; i >= 0; i--) {
        if (i >= (int)tb.size()) return false;
        if (ta[i] != tb[i]) return ta[i] < tb[i];
    }
    if (ta.size() != tb.size()) return ta.size() < tb.size();
    return a < b;
}

bool team_rank_less(const string& a, const string& b) {
    if (use_cache) return team_rank_less_cached(a, b);
    int sa, pa, sb, pb;
    vector<int> ta, tb;
    get_ranking_data(a, sa, pa, ta);
    get_ranking_data(b, sb, pb, tb);
    if (sa != sb) return sa > sb;
    if (pa != pb) return pa < pb;
    for (int i = (int)ta.size() - 1; i >= 0; i--) {
        if (i >= (int)tb.size()) return false;
        if (ta[i] != tb[i]) return ta[i] < tb[i];
    }
    if (ta.size() != tb.size()) return ta.size() < tb.size();
    return a < b;
}

vector<string> compute_ranking() {
    use_cache = false;
    vector<string> result;
    for (const auto& p : teams) result.push_back(p.first);
    sort(result.begin(), result.end(), team_rank_less);
    return result;
}

string get_problem_display(const Team& t, int pid, bool frozen) {
    const ProblemStatus& p = t.problems[pid];
    if (frozen && !p.frozen_submissions.empty()) {
        int wrong_before = p.wrong_before_AC;
        int after_count = p.frozen_submissions.size();
        if (wrong_before == 0) return "0/" + to_string(after_count);
        return "-" + to_string(wrong_before) + "/" + to_string(after_count);
    }
    if (p.solved) {
        if (p.wrong_before_AC == 0) return "+";
        return "+" + to_string(p.wrong_before_AC);
    }
    int wrong = p.wrong_before_AC;
    if (wrong == 0) return ".";
    return "-" + to_string(wrong);
}

void output_scoreboard(const vector<string>& ranking) {
    for (size_t r = 0; r < ranking.size(); r++) {
        const Team& t = teams[ranking[r]];
        cout << t.name << " " << (r + 1) << " ";
        int solved = 0, penalty = 0;
        for (int i = 0; i < t.problem_count; i++) {
            if (t.problems[i].solved) {
                solved++;
                penalty += 20 * t.problems[i].wrong_before_AC + t.problems[i].first_AC_time;
            }
        }
        cout << solved << " " << penalty;
        for (int i = 0; i < t.problem_count; i++) {
            cout << " " << get_problem_display(t, i, scoreboard_frozen);
        }
        cout << "\n";
    }
}

void process_submission(const string& team_name, const string& problem_name, const string& status, int time) {
    Team& t = teams[team_name];
    int pid = problem_id(problem_name[0]);
    ProblemStatus& p = t.problems[pid];
    
    t.all_submissions.push_back({problem_name, status, time});
    
    if (scoreboard_frozen && !p.solved) {
        p.frozen_submissions.push_back({status, time});
        return;
    }
    
    if (p.solved) return;
    rank_cache_valid = false;
    if (is_accepted(status)) {
        p.solved = true;
        p.first_AC_time = time;
        // wrong_before_AC already counts previous submissions
    } else {
        p.wrong_before_AC++;
    }
}

void unfreeze_problem(const string& team_name, int pid) {
    Team& t = teams[team_name];
    ProblemStatus& p = t.problems[pid];
    for (const auto& sub : p.frozen_submissions) {
        if (p.solved) {
            // already solved before this batch, just count wrong
            if (!is_accepted(sub.first)) p.wrong_before_AC++;
        } else {
            if (is_accepted(sub.first)) {
                p.solved = true;
                p.first_AC_time = sub.second;
            } else {
                p.wrong_before_AC++;
            }
        }
    }
    p.frozen_submissions.clear();
    rank_cache_valid = false;
}

bool has_frozen_problems(const string& team_name) {
    const Team& t = teams[team_name];
    for (int i = 0; i < t.problem_count; i++) {
        if (!t.problems[i].frozen_submissions.empty()) return true;
    }
    return false;
}

int get_smallest_frozen_problem(const string& team_name) {
    const Team& t = teams[team_name];
    for (int i = 0; i < t.problem_count; i++) {
        if (!t.problems[i].frozen_submissions.empty()) return i;
    }
    return -1;
}

int main() {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);
    
    string cmd;
    while (cin >> cmd) {
        if (cmd == "ADDTEAM") {
            string name;
            cin >> name;
            if (competition_started) {
                cout << "[Error]Add failed: competition has started.\n";
            } else if (teams.count(name)) {
                cout << "[Error]Add failed: duplicated team name.\n";
            } else {
                teams[name] = Team(name, 0);
                team_order.push_back(name);
                cout << "[Info]Add successfully.\n";
            }
        } else if (cmd == "START") {
            string d, p;
            cin >> d >> duration_time >> p >> problem_count;
            if (competition_started) {
                cout << "[Error]Start failed: competition has started.\n";
            } else {
                competition_started = true;
                for (auto& it : teams) {
                    it.second.problem_count = problem_count;
                    it.second.problems.resize(problem_count);
                }
                last_flush_ranking.clear();
                for (const auto& it : teams) last_flush_ranking.push_back(it.first);
                sort(last_flush_ranking.begin(), last_flush_ranking.end());
                cout << "[Info]Competition starts.\n";
            }
        } else if (cmd == "SUBMIT") {
            string problem_name, by, team_name, with, status, at;
            int time;
            cin >> problem_name >> by >> team_name >> with >> status >> at >> time;
            process_submission(team_name, problem_name, status, time);
        } else if (cmd == "FLUSH") {
            last_flush_ranking = compute_ranking();
            cout << "[Info]Flush scoreboard.\n";
        } else if (cmd == "FREEZE") {
            if (scoreboard_frozen) {
                cout << "[Error]Freeze failed: scoreboard has been frozen.\n";
            } else {
                scoreboard_frozen = true;
                cout << "[Info]Freeze scoreboard.\n";
            }
        } else if (cmd == "SCROLL") {
            if (!scoreboard_frozen) {
                cout << "[Error]Scroll failed: scoreboard has not been frozen.\n";
            } else {
                cout << "[Info]Scroll scoreboard.\n";
                last_flush_ranking = compute_ranking();
                output_scoreboard(last_flush_ranking);
                
                update_rank_cache();
                use_cache = true;
                while (true) {
                    vector<string> ranking;
                    for (const auto& p : teams) ranking.push_back(p.first);
                    sort(ranking.begin(), ranking.end(), team_rank_less);
                    string target_team;
                    int target_problem = -1;
                    for (int i = (int)ranking.size() - 1; i >= 0; i--) {
                        if (has_frozen_problems(ranking[i])) {
                            target_team = ranking[i];
                            target_problem = get_smallest_frozen_problem(ranking[i]);
                            break;
                        }
                    }
                    if (target_problem < 0) break;
                    
                    int old_rank = -1;
                    for (size_t i = 0; i < ranking.size(); i++) {
                        if (ranking[i] == target_team) { old_rank = i + 1; break; }
                    }
                    
                    unfreeze_problem(target_team, target_problem);
                    update_team_cache(target_team);
                    
                    vector<string> new_ranking;
                    for (const auto& p : teams) new_ranking.push_back(p.first);
                    sort(new_ranking.begin(), new_ranking.end(), team_rank_less);
                    int new_rank = -1;
                    for (size_t i = 0; i < new_ranking.size(); i++) {
                        if (new_ranking[i] == target_team) { new_rank = i + 1; break; }
                    }
                    
                    if (new_rank >= 0 && new_rank < old_rank) {
                        string replaced_team = ranking[new_rank - 1];
                        int solved, penalty;
                        vector<int> st;
                        get_ranking_data(target_team, solved, penalty, st);
                        cout << target_team << " " << replaced_team << " " << solved << " " << penalty << "\n";
                    }
                }
                
                scoreboard_frozen = false;
                use_cache = false;
                last_flush_ranking = compute_ranking();
                output_scoreboard(last_flush_ranking);
            }
        } else if (cmd == "QUERY_RANKING") {
            string name;
            cin >> name;
            if (!teams.count(name)) {
                cout << "[Error]Query ranking failed: cannot find the team.\n";
            } else {
                cout << "[Info]Complete query ranking.\n";
                if (scoreboard_frozen) {
                    cout << "[Warning]Scoreboard is frozen. The ranking may be inaccurate until it were scrolled.\n";
                }
                int rank = -1;
                for (size_t i = 0; i < last_flush_ranking.size(); i++) {
                    if (last_flush_ranking[i] == name) { rank = i + 1; break; }
                }
                if (rank < 0) rank = last_flush_ranking.size() + 1;
                cout << name << " NOW AT RANKING " << rank << "\n";
            }
        } else if (cmd == "QUERY_SUBMISSION") {
            string name, where, problem_part, and_str, status_part;
            cin >> name >> where >> problem_part >> and_str >> status_part;
            string problem_val = problem_part.substr(8);   // after "PROBLEM="
            string status_val = status_part.substr(7);    // after "STATUS="
            
            if (!teams.count(name)) {
                cout << "[Error]Query submission failed: cannot find the team.\n";
            } else {
                cout << "[Info]Complete query submission.\n";
                const Team& t = teams[name];
                Submission last_match = {"", "", -1};
                for (int i = (int)t.all_submissions.size() - 1; i >= 0; i--) {
                    const auto& s = t.all_submissions[i];
                    bool problem_ok = (problem_val == "ALL" || s.problem == problem_val);
                    bool status_ok = (status_val == "ALL" || s.status == status_val);
                    if (problem_ok && status_ok) {
                        last_match = s;
                        break;
                    }
                }
                if (last_match.time < 0) {
                    cout << "Cannot find any submission.\n";
                } else {
                    cout << name << " " << last_match.problem << " " << last_match.status << " " << last_match.time << "\n";
                }
            }
        } else if (cmd == "END") {
            cout << "[Info]Competition ends.\n";
            break;
        }
    }
    return 0;
}
