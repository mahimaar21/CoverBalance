#include "httplib.h"
#include <sqlite3.h>

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>

using namespace std;

sqlite3* db = nullptr;

// ------------------------------
// HTML ESCAPING
// ------------------------------

string escapeHTML(const string& text) {
    string result;

    for (char c : text) {
        if (c == '&') result += "&amp;";
        else if (c == '<') result += "&lt;";
        else if (c == '>') result += "&gt;";
        else if (c == '"') result += "&quot;";
        else if (c == '\'') result += "&#39;";
        else result += c;
    }

    return result;
}

// ------------------------------
// DATABASE SETUP
// ------------------------------

bool runSQL(const string& sql) {
    char* error = nullptr;

    int result = sqlite3_exec(
        db, sql.c_str(), nullptr, nullptr, &error
    );

    if (result != SQLITE_OK) {
        cerr << "SQL Error: " << error << endl;
        sqlite3_free(error);
        return false;
    }

    return true;
}

void createDatabase() {
    runSQL("PRAGMA foreign_keys = ON;");

    runSQL(
        "CREATE TABLE IF NOT EXISTS Teachers ("
        "teacher_id TEXT PRIMARY KEY,"
        "teacher_name TEXT NOT NULL,"
        "subjects TEXT NOT NULL);"
    );

    runSQL(
        "CREATE TABLE IF NOT EXISTS Timetable ("
        "timetable_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "teacher_id TEXT NOT NULL,"
        "day TEXT NOT NULL,"
        "period INTEGER NOT NULL CHECK(period BETWEEN 1 AND 9),"
        "class_name TEXT NOT NULL,"
        "subject TEXT NOT NULL,"
        "FOREIGN KEY (teacher_id) REFERENCES Teachers(teacher_id),"
        "UNIQUE (teacher_id, day, period));"
    );

    runSQL(
        "CREATE TABLE IF NOT EXISTS Substitutions ("
        "substitution_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "absent_teacher_id TEXT NOT NULL,"
        "substitute_teacher_id TEXT NOT NULL,"
        "day TEXT NOT NULL,"
        "period INTEGER NOT NULL,"
        "class_name TEXT NOT NULL,"
        "subject TEXT NOT NULL,"
        "FOREIGN KEY (absent_teacher_id) REFERENCES Teachers(teacher_id),"
        "FOREIGN KEY (substitute_teacher_id) REFERENCES Teachers(teacher_id),"
        "UNIQUE (day, period, class_name));"
    );
}

// ------------------------------
// SAMPLE TEACHERS AND TIMETABLE
// ------------------------------

void addSampleData() {
    sqlite3_stmt* stmt;

    sqlite3_prepare_v2(
        db,
        "SELECT COUNT(*) FROM Teachers;",
        -1,
        &stmt,
        nullptr
    );

    int count = 0;

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        count = sqlite3_column_int(stmt, 0);
    }

    sqlite3_finalize(stmt);

    if (count > 0) return;

    // Five fictional teachers
    runSQL(
        "INSERT INTO Teachers VALUES "
        "('T101','Ananya','Maths,Science'),"
        "('T102','Ravi','English,Social Science'),"
        "('T103','Meena','Maths,English'),"
        "('T104','Karthik','Science,Social Science'),"
        "('T105','Divya','English,Science');"
    );

    // Fictional Monday timetable
    runSQL(
        "INSERT INTO Timetable "
        "(teacher_id,day,period,class_name,subject) VALUES "

        // Ananya - T101
        "('T101','Monday',1,'8A','Maths'),"
        "('T101','Monday',2,'8B','Science'),"
        "('T101','Monday',3,'8A','Maths'),"
        "('T101','Monday',4,'8C','Science'),"
        "('T101','Monday',5,'8B','Maths'),"
        "('T101','Monday',7,'8A','Science'),"
        "('T101','Monday',9,'8C','Maths'),"

        // Ravi - T102
        "('T102','Monday',1,'8B','English'),"
        "('T102','Monday',3,'8C','Social Science'),"
        "('T102','Monday',4,'8A','English'),"
        "('T102','Monday',6,'8B','Social Science'),"
        "('T102','Monday',8,'8C','English'),"

        // Meena - T103
        "('T103','Monday',2,'8A','Maths'),"
        "('T103','Monday',4,'8B','English'),"
        "('T103','Monday',5,'8C','Maths'),"
        "('T103','Monday',7,'8B','Maths'),"
        "('T103','Monday',8,'8A','English'),"

        // Karthik - T104
        "('T104','Monday',1,'8C','Science'),"
        "('T104','Monday',3,'8B','Science'),"
        "('T104','Monday',4,'8A','Social Science'),"
        "('T104','Monday',6,'8C','Social Science'),"
        "('T104','Monday',7,'8B','Science'),"
        "('T104','Monday',9,'8A','Science'),"

        // Divya - T105
        "('T105','Monday',2,'8C','English'),"
        "('T105','Monday',3,'8B','Science'),"
        "('T105','Monday',5,'8A','English'),"
        "('T105','Monday',6,'8C','Science'),"
        "('T105','Monday',8,'8B','English'),"
        "('T105','Monday',9,'8A','Science');"
    );
}

// ------------------------------
// TEACHER QUALIFICATION CHECK
// ------------------------------

string lowerText(string text) {
    transform(
        text.begin(),
        text.end(),
        text.begin(),
        [](unsigned char c) {
            return static_cast<char>(tolower(c));
        }
    );

    return text;
}

bool isQualified(
    const string& subjects,
    const string& subject
) {
    string list = lowerText(subjects);
    string wanted = lowerText(subject);

    size_t start = 0;

    while (start <= list.length()) {
        size_t end = list.find(',', start);

        string item = list.substr(
            start,
            end == string::npos ? string::npos : end - start
        );

        size_t first = item.find_first_not_of(" \t");
        size_t last = item.find_last_not_of(" \t");

        if (first != string::npos) {
            item = item.substr(first, last - first + 1);
        }

        if (item == wanted) return true;

        if (end == string::npos) break;

        start = end + 1;
    }

    return false;
}

// ------------------------------
// CHECK TEACHER AVAILABILITY
// ------------------------------

bool isFree(
    const string& teacherID,
    const string& day,
    int period
) {
    sqlite3_stmt* stmt;

    const char* sql =
        "SELECT "
        "(SELECT COUNT(*) FROM Timetable "
        "WHERE teacher_id=? AND day=? AND period=?) + "
        "(SELECT COUNT(*) FROM Substitutions "
        "WHERE substitute_teacher_id=? AND day=? AND period=?);";

    sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);

    sqlite3_bind_text(stmt, 1, teacherID.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, day.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 3, period);

    sqlite3_bind_text(stmt, 4, teacherID.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, day.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 6, period);

    bool free = false;

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        free = sqlite3_column_int(stmt, 0) == 0;
    }

    sqlite3_finalize(stmt);

    return free;
}

// ------------------------------
// COUNT EXISTING SUBSTITUTIONS
// ------------------------------

int coverCount(
    const string& teacherID,
    const string& day
) {
    sqlite3_stmt* stmt;

    sqlite3_prepare_v2(
        db,
        "SELECT COUNT(*) FROM Substitutions "
        "WHERE substitute_teacher_id=? AND day=?;",
        -1,
        &stmt,
        nullptr
    );

    sqlite3_bind_text(stmt, 1, teacherID.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, day.c_str(), -1, SQLITE_TRANSIENT);

    int count = 0;

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        count = sqlite3_column_int(stmt, 0);
    }

    sqlite3_finalize(stmt);

    return count;
}

// ------------------------------
// ADD TEACHER
// ------------------------------

bool addTeacher(
    const string& id,
    const string& name,
    const string& subjects
) {
    sqlite3_stmt* stmt;

    sqlite3_prepare_v2(
        db,
        "INSERT INTO Teachers "
        "(teacher_id,teacher_name,subjects) VALUES (?,?,?);",
        -1,
        &stmt,
        nullptr
    );

    sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, subjects.c_str(), -1, SQLITE_TRANSIENT);

    bool success = sqlite3_step(stmt) == SQLITE_DONE;

    sqlite3_finalize(stmt);

    return success;
}

// ------------------------------
// ADD TIMETABLE ENTRY
// ------------------------------

bool addTimetable(
    const string& id,
    const string& day,
    int period,
    const string& className,
    const string& subject
) {
    sqlite3_stmt* stmt;

    sqlite3_prepare_v2(
        db,
        "INSERT INTO Timetable "
        "(teacher_id,day,period,class_name,subject) "
        "VALUES (?,?,?,?,?);",
        -1,
        &stmt,
        nullptr
    );

    sqlite3_bind_text(stmt, 1, id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, day.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 3, period);
    sqlite3_bind_text(stmt, 4, className.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, subject.c_str(), -1, SQLITE_TRANSIENT);

    bool success = sqlite3_step(stmt) == SQLITE_DONE;

    sqlite3_finalize(stmt);

    return success;
}

// ------------------------------
// STRUCTURES
// ------------------------------

struct Teacher {
    string id;
    string name;
    string subjects;
};

struct AbsentClass {
    int period;
    string className;
    string subject;
};

// ------------------------------
// GENERATE SUBSTITUTIONS
// ------------------------------

string generateAssignments(
    const string& absentID,
    const string& day
) {
    string result = "<h2>Substitution Results</h2>";

    sqlite3_stmt* stmt;

    // Check absent teacher
    sqlite3_prepare_v2(
        db,
        "SELECT teacher_name FROM Teachers WHERE teacher_id=?;",
        -1,
        &stmt,
        nullptr
    );

    sqlite3_bind_text(stmt, 1, absentID.c_str(), -1, SQLITE_TRANSIENT);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);

        return "<p>Teacher ID not found.</p><a href='/'>Go back</a>";
    }

    string absentName =
        reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));

    sqlite3_finalize(stmt);

    // Prevent duplicate generation
    sqlite3_prepare_v2(
        db,
        "SELECT COUNT(*) FROM Substitutions "
        "WHERE absent_teacher_id=? AND day=?;",
        -1,
        &stmt,
        nullptr
    );

    sqlite3_bind_text(stmt, 1, absentID.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, day.c_str(), -1, SQLITE_TRANSIENT);

    int previous = 0;

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        previous = sqlite3_column_int(stmt, 0);
    }

    sqlite3_finalize(stmt);

    if (previous > 0) {
        return
            "<p>Assignments already exist for this teacher and day. "
            "Clear the old assignments before generating again.</p>"
            "<a href='/'>Go back</a>";
    }

    // Get absent teacher's timetable
    vector<AbsentClass> classes;

    sqlite3_prepare_v2(
        db,
        "SELECT period,class_name,subject FROM Timetable "
        "WHERE teacher_id=? AND day=? ORDER BY period;",
        -1,
        &stmt,
        nullptr
    );

    sqlite3_bind_text(stmt, 1, absentID.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, day.c_str(), -1, SQLITE_TRANSIENT);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        AbsentClass item;

        item.period = sqlite3_column_int(stmt, 0);
        item.className =
            reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        item.subject =
            reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));

        classes.push_back(item);
    }

    sqlite3_finalize(stmt);

    if (classes.empty()) {
        return
            "<p>No timetable entries found for this teacher on this day.</p>"
            "<a href='/'>Go back</a>";
    }

    result += "<p>Absent teacher: " + escapeHTML(absentName) + "</p>";
    result += "<table border='1' cellpadding='8'>";
    result +=
        "<tr><th>Period</th><th>Class</th><th>Subject</th>"
        "<th>Substitute</th><th>Reason</th></tr>";

    runSQL("BEGIN TRANSACTION;");

    for (const auto& lesson : classes) {

        vector<Teacher> candidates;

        // Find teachers who are free
        sqlite3_prepare_v2(
            db,
            "SELECT teacher_id,teacher_name,subjects "
            "FROM Teachers WHERE teacher_id<>?;",
            -1,
            &stmt,
            nullptr
        );

        sqlite3_bind_text(
            stmt, 1, absentID.c_str(), -1, SQLITE_TRANSIENT
        );

        while (sqlite3_step(stmt) == SQLITE_ROW) {
            Teacher teacher;

            teacher.id =
                reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));

            teacher.name =
                reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));

            teacher.subjects =
                reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));

            if (isFree(teacher.id, day, lesson.period)) {
                candidates.push_back(teacher);
            }
        }

        sqlite3_finalize(stmt);

        // Qualified teachers first.
        // If equally qualified, prefer the lowest cover workload.
        sort(
            candidates.begin(),
            candidates.end(),
            [&](const Teacher& a, const Teacher& b) {

                bool aQualified = isQualified(a.subjects, lesson.subject);
                bool bQualified = isQualified(b.subjects, lesson.subject);

                if (aQualified != bQualified) {
                    return aQualified > bQualified;
                }

                return coverCount(a.id, day) < coverCount(b.id, day);
            }
        );

        if (candidates.empty()) {
            result +=
                "<tr><td>" + to_string(lesson.period) +
                "</td><td>" + escapeHTML(lesson.className) +
                "</td><td>" + escapeHTML(lesson.subject) +
                "</td><td>Not found</td><td>No free teacher</td></tr>";

            continue;
        }

        Teacher chosen = candidates[0];

        bool qualified = isQualified(chosen.subjects, lesson.subject);

        // Save the assignment
        sqlite3_prepare_v2(
            db,
            "INSERT INTO Substitutions "
            "(absent_teacher_id,substitute_teacher_id,day,period,"
            "class_name,subject) VALUES (?,?,?,?,?,?);",
            -1,
            &stmt,
            nullptr
        );

        sqlite3_bind_text(stmt, 1, absentID.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, chosen.id.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, day.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 4, lesson.period);
        sqlite3_bind_text(stmt, 5, lesson.className.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 6, lesson.subject.c_str(), -1, SQLITE_TRANSIENT);

        int saved = sqlite3_step(stmt);
        sqlite3_finalize(stmt);

        if (saved == SQLITE_DONE) {
            result +=
                "<tr><td>" + to_string(lesson.period) +
                "</td><td>" + escapeHTML(lesson.className) +
                "</td><td>" + escapeHTML(lesson.subject) +
                "</td><td>" + escapeHTML(chosen.name) +
                " (" + escapeHTML(chosen.id) + ")</td><td>" +
                (qualified ? "Subject qualified" :
                "Free, but not subject-qualified") +
                "</td></tr>";
        } else {
            result +=
                "<tr><td>" + to_string(lesson.period) +
                "</td><td>" + escapeHTML(lesson.className) +
                "</td><td>" + escapeHTML(lesson.subject) +
                "</td><td>Not saved</td><td>Database conflict</td></tr>";
        }
    }

    runSQL("COMMIT;");

    result += "</table>";
    result += "<p>Assignments have been saved.</p>";
    result += "<a href='/'>Return to home page</a>";

    return result;
}

// ------------------------------
// VIEW DATABASE RECORDS
// ------------------------------

string showData() {
    string page = "<h2>Teacher Records</h2>";

    sqlite3_stmt* stmt;

    sqlite3_prepare_v2(
        db,
        "SELECT teacher_id,teacher_name,subjects "
        "FROM Teachers ORDER BY teacher_id;",
        -1,
        &stmt,
        nullptr
    );

    page += "<table border='1' cellpadding='8'>";
    page += "<tr><th>ID</th><th>Name</th><th>Subjects</th></tr>";

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        page += "<tr>";

        for (int i = 0; i < 3; i++) {
            page += "<td>";
            page += escapeHTML(
                reinterpret_cast<const char*>(sqlite3_column_text(stmt, i))
            );
            page += "</td>";
        }

        page += "</tr>";
    }

    sqlite3_finalize(stmt);

    page += "</table>";
    page += "<h2>Substitution Assignments</h2>";

    page += "<table border='1' cellpadding='8'>";
    page +=
        "<tr><th>Absent Teacher</th><th>Substitute</th>"
        "<th>Day</th><th>Period</th><th>Class</th><th>Subject</th></tr>";

    sqlite3_prepare_v2(
        db,
        "SELECT absent_teacher_id,substitute_teacher_id,day,period,"
        "class_name,subject FROM Substitutions ORDER BY day,period;",
        -1,
        &stmt,
        nullptr
    );

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        page += "<tr>";

        for (int i = 0; i < 6; i++) {
            page += "<td>";

            if (i == 3) {
                page += to_string(sqlite3_column_int(stmt, i));
            } else {
                page += escapeHTML(
                    reinterpret_cast<const char*>(
                        sqlite3_column_text(stmt, i)
                    )
                );
            }

            page += "</td>";
        }

        page += "</tr>";
    }

    sqlite3_finalize(stmt);

    page += "</table>";
    page += "<p><a href='/'>Return to home page</a></p>";

    return page;
}

// ------------------------------
// MAIN PROGRAM
// ------------------------------

int main() {

    if (sqlite3_open("coverbalance.db", &db) != SQLITE_OK) {
        cerr << "Could not open database." << endl;
        return 1;
    }

    createDatabase();
    addSampleData();

    httplib::Server server;

    // Open the homepage
    server.Get("/", [](const httplib::Request& req,
                       httplib::Response& res) {

        ifstream file("index.html");

        if (!file.is_open()) {
            res.set_content(
                "Could not find index.html",
                "text/plain"
            );
            return;
        }

        string page(
            (istreambuf_iterator<char>(file)),
            istreambuf_iterator<char>()
        );

        res.set_content(page, "text/html");
    });

    // Add teacher
    server.Post("/add_teacher",
        [](const httplib::Request& req, httplib::Response& res) {

        string id = req.get_param_value("teacher_id");
        string name = req.get_param_value("teacher_name");
        string subjects = req.get_param_value("subjects");

        if (id.empty() || name.empty() || subjects.empty()) {
            res.set_content("Please fill in all teacher details.",
                            "text/plain");
            return;
        }

        if (addTeacher(id, name, subjects)) {
            res.set_redirect("/");
        } else {
            res.set_content(
                "Could not add teacher. Check the ID is not duplicated.",
                "text/plain"
            );
        }
    });

    // Add timetable
    server.Post("/add_timetable",
        [](const httplib::Request& req, httplib::Response& res) {

        string id = req.get_param_value("teacher_id");
        string day = req.get_param_value("day");
        string className = req.get_param_value("class_name");
        string subject = req.get_param_value("subject");
        string periodText = req.get_param_value("period");

        int period = 0;

        try {
            period = stoi(periodText);
        } catch (...) {
            res.set_content("Invalid period.", "text/plain");
            return;
        }

        if (id.empty() || day.empty() ||
            className.empty() || subject.empty() ||
            period < 1 || period > 9) {

            res.set_content("Please enter valid timetable details.",
                            "text/plain");
            return;
        }

        if (addTimetable(id, day, period, className, subject)) {
            res.set_redirect("/");
        } else {
            res.set_content(
                "Could not add timetable entry. Check the teacher ID "
                "and make sure that teacher does not already have a "
                "class in that period.",
                "text/plain"
            );
        }
    });

    // Generate substitutions
    server.Post("/assign",
        [](const httplib::Request& req, httplib::Response& res) {

        string absentID =
            req.get_param_value("absent_teacher_id");

        string day = req.get_param_value("day");

        if (absentID.empty() || day.empty()) {
            res.set_content(
                "Please enter the absent teacher and day.",
                "text/plain"
            );
            return;
        }

        string page = generateAssignments(absentID, day);

        res.set_content(page, "text/html");
    });

    // View records
    server.Get("/data",
        [](const httplib::Request& req, httplib::Response& res) {

        res.set_content(showData(), "text/html");
    });

    cout << "CoverBalance is running!" << endl;
    cout << "Open http://localhost:8080 in your browser." << endl;

    server.listen("127.0.0.1", 8080);

    sqlite3_close(db);

    return 0;
}
