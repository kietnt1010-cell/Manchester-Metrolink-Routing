#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>
#include "sqlite3.h"
 
using namespace std;
 
const double TRANSFER_TIME = 300.0;       
const double TRANSFER_PENALTY = 10000.0; 
const double EARTH_RADIUS = 6371000.0;   

const double MAX_SPEED = 20.0;
const double PI = 3.14159265358979323846;  
const double INF = 1e18;

struct Node {
    int id;
    string name;
    double lat, lon;
};
 

struct Edge {
    int to;            
    double weight;     
    bool is_transfer;  
};

struct AStarNode {
    int id;
    double f_score;  
    double g_score; 
    bool operator>(const AStarNode& other) const { return f_score > other.f_score; }
};
 
struct PeakHour {
    int start_sec, end_sec;  
    double multiplier;       
    double extra_wait;       
};
 
unordered_map<int, Node> graph_nodes;         
unordered_map<int, vector<Edge>> adj_list;     
vector<PeakHour> peak_hours;
int parseTime(const string& s) {
    if (s.size() < 5 || s[2] != ':' || !isdigit(s[0]) || !isdigit(s[1]) || !isdigit(s[3]) || !isdigit(s[4]))
        return 0;
    int h = stoi(s.substr(0, 2)), m = stoi(s.substr(3, 2));
    if (h > 23 || m > 59) return 0;
    return h * 3600 + m * 60;
}
 
double toRadians(double degree) { return degree * PI / 180.0; }
double heuristic(int u, int target) {
    const Node& a = graph_nodes[u];
    const Node& b = graph_nodes[target];
    double lat1 = toRadians(a.lat), lon1 = toRadians(a.lon);
    double lat2 = toRadians(b.lat), lon2 = toRadians(b.lon);
    double dLat = lat2 - lat1, dLon = lon2 - lon1;
    double h = sin(dLat / 2) * sin(dLat / 2) + cos(lat1) * cos(lat2) * sin(dLon / 2) * sin(dLon / 2);
    return EARTH_RADIUS * 2 * atan2(sqrt(h), sqrt(1 - h)) / MAX_SPEED;
}
pair<double, double> peakAt(int second_of_day) {
    for (const auto& ph : peak_hours)
        if (second_of_day >= ph.start_sec && second_of_day <= ph.end_sec) return {ph.multiplier, ph.extra_wait};
    return {1.0, 0.0};
}
 
string jsonEscape(const string& s) {
    string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out;
}
 
void printError(const string& message) {
    cout << "{\"status\": \"error\", \"message\": \"" << jsonEscape(message) << "\"}";
}

void loadGraph(const char* db_path) {
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(db_path, &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        cerr << "Khong mo duoc " << db_path << ": " << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return;
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT gio_bat_dau, gio_ket_thuc, he_so_luu_luong, thoi_gian_cho_tau "
                               "FROM KhungGioCaoDiem;", -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char* t_start = (const char*)sqlite3_column_text(stmt, 0);
            const char* t_end = (const char*)sqlite3_column_text(stmt, 1);
            peak_hours.push_back({parseTime(t_start ? t_start : ""), parseTime(t_end ? t_end : ""),
                                  sqlite3_column_double(stmt, 2), sqlite3_column_double(stmt, 3)});
        }
        sqlite3_finalize(stmt);
    }
    if (sqlite3_prepare_v2(db, "SELECT node_id, stop_name, stop_lat, stop_lon FROM Tram WHERE status = 1;",
                           -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            int id = sqlite3_column_int(stmt, 0);
            graph_nodes[id] = {id, (const char*)sqlite3_column_text(stmt, 1),
                               sqlite3_column_double(stmt, 2), sqlite3_column_double(stmt, 3)};
        }
        sqlite3_finalize(stmt);
    }
    int train_edges = 0;
    if (sqlite3_prepare_v2(db, "SELECT u, v, MIN(travel_time) FROM Ket_Noi GROUP BY u, v;",
                           -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            int u = sqlite3_column_int(stmt, 0), v = sqlite3_column_int(stmt, 1);
            if (graph_nodes.count(u) && graph_nodes.count(v)) {
                adj_list[u].push_back({v, sqlite3_column_double(stmt, 2), false});
                train_edges++;
            }
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_close(db);
    unordered_map<string, vector<int>> by_name;
    for (const auto& p : graph_nodes) by_name[p.second.name].push_back(p.first);
    int transfer_edges = 0;
    for (const auto& station : by_name)
        for (int u : station.second)
            for (int v : station.second)
                if (u != v) {
                    adj_list[u].push_back({v, TRANSFER_TIME, true});
                    transfer_edges++;
                }
 
    cerr << "Do thi: " << graph_nodes.size() << " nut, " << train_edges << " canh chay tau, "
         << transfer_edges << " canh doi tuyen, " << peak_hours.size() << " khung gio cao diem\n";
}
void findPathAStar(int start_id, int goal_id, int mode, int start_time_sec) {
    if (!graph_nodes.count(start_id) || !graph_nodes.count(goal_id)) {
        printError("Not found");
        return;
    }
    const string goal_name = graph_nodes[goal_id].name;
    const string start_name = graph_nodes[start_id].name;
    auto h = [&](int n) { return mode == 2 ? 0.0 : heuristic(n, goal_id); };
 
    unordered_map<int, double> g_score;  // chi phí tốt nhất đã biết theo chế độ đang dùng
    unordered_map<int, double> t_score;  // thời gian thật (giây) theo đường tốt nhất đó
    unordered_map<int, int> came_from;   // nút trước trên đường tốt nhất
    priority_queue<AStarNode, vector<AStarNode>, greater<AStarNode>> open_set;
 
    for (const auto& p : graph_nodes) g_score[p.first] = INF;
    for (const auto& p : graph_nodes) {
        if (p.second.name == start_name) {
            g_score[p.first] = 0;
            t_score[p.first] = 0;
            open_set.push({p.first, h(p.first), 0});
        }
    }
    while (!open_set.empty()) {
        AStarNode top = open_set.top();
        open_set.pop();
        int u = top.id;

        if (graph_nodes[u].name == goal_name) {

            struct Step { int id; double step_time; bool is_transfer; };
            vector<Step> steps;
            int curr = u;
            while (came_from.count(curr)) {
                int prev = came_from[curr];

                pair<double, double> peak = peakAt((start_time_sec + (int)t_score[prev]) % 86400);
                Step step = {curr, 0, false};
                for (const Edge& e : adj_list[prev]) {
                    if (e.to == curr) {
                        step.step_time = e.weight * peak.first + (e.is_transfer ? peak.second : 0);
                        step.is_transfer = e.is_transfer;
                        break;
                    }
                }
                steps.push_back(step);
                curr = prev;
            }
            steps.push_back({curr, 0, false});  
            reverse(steps.begin(), steps.end());
 
            double total = 0;
            for (const Step& s : steps) total += s.step_time;
            cout << "{\"status\": \"success\",\"total_time\": " << total << ",\"path\": [";
            double arrival = 0;  
            for (size_t i = 0; i < steps.size(); ++i) {
                const Node& n = graph_nodes[steps[i].id];
                arrival += steps[i].step_time;
                if (i > 0) cout << ",";  
                cout << "{\"name\": \"" << jsonEscape(n.name) << "\","
                     << "\"lat\": " << n.lat << ","
                     << "\"lon\": " << n.lon << ","
                     << "\"step_time\": " << steps[i].step_time << ","
                     << "\"is_transfer\": " << (steps[i].is_transfer ? "true" : "false") << ","
                     << "\"arrival_time\": " << arrival << "}";
            }
            cout << "]}";
            return;
        }

        if (top.g_score > g_score[u]) continue;

        pair<double, double> peak = peakAt((start_time_sec + (int)t_score[u]) % 86400);
        double mult = peak.first, wait = peak.second;
 
        for (const Edge& e : adj_list[u]) {
            double seconds = e.weight * mult + (e.is_transfer ? wait : 0);  

            double cost = (mode == 2) ? (e.is_transfer ? TRANSFER_PENALTY + wait : 1.0 * mult) : seconds;
            if (g_score[u] + cost < g_score[e.to]) {
                g_score[e.to] = g_score[u] + cost;
                t_score[e.to] = t_score[u] + seconds;
                came_from[e.to] = u;
                open_set.push({e.to, g_score[e.to] + h(e.to), g_score[e.to]});
            }
        }
    }
    printError("Not found"); 
int main(int argc, char* argv[]) {
    if (argc < 4) {
        cerr << "Cach dung: metro.exe <nut di> <nut den> <che do 1|2> [HH:MM]\n";
        return 1;
    }
    int start, goal, mode;
    try {
        start = stoi(argv[1]);
        goal = stoi(argv[2]);
        mode = stoi(argv[3]);
    } catch (...) {  
        printError("Invalid arguments");
        return 1;
    }
    int start_time_sec = (argc >= 5) ? parseTime(argv[4]) : 0;  // thiếu giờ -> 00:00
    cerr << "Tham so: " << start << " " << goal << " " << mode << " " << start_time_sec << "\n";

    cout << setprecision(10);
    loadGraph("metrolink.db");
    findPathAStar(start, goal, mode, start_time_sec);
    return 0;
}


