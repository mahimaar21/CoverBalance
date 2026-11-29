PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS Teachers (
    teacher_id TEXT PRIMARY KEY,
    teacher_name TEXT NOT NULL,
    subjects TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS Timetable (
    timetable_id INTEGER PRIMARY KEY AUTOINCREMENT,
    teacher_id TEXT NOT NULL,
    day TEXT NOT NULL,
    period INTEGER NOT NULL CHECK(period BETWEEN 1 AND 9),
    class_name TEXT NOT NULL,
    subject TEXT NOT NULL,
    FOREIGN KEY (teacher_id)
        REFERENCES Teachers(teacher_id),
    UNIQUE (teacher_id, day, period)
);

CREATE TABLE IF NOT EXISTS Substitutions (
    substitution_id INTEGER PRIMARY KEY AUTOINCREMENT,
    absent_teacher_id TEXT NOT NULL,
    substitute_teacher_id TEXT NOT NULL,
    day TEXT NOT NULL,
    period INTEGER NOT NULL,
    class_name TEXT NOT NULL,
    subject TEXT NOT NULL,
    FOREIGN KEY (absent_teacher_id)
        REFERENCES Teachers(teacher_id),
    FOREIGN KEY (substitute_teacher_id)
        REFERENCES Teachers(teacher_id),
    UNIQUE (day, period, class_name)
);
