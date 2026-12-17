#pragma once

enum class Priority { normal, urgent };

struct Job {
    int id;
    int pages;
    int copies;
    bool duplex;
    Priority priority;
};

bool valid_job(const Job& job);
int required_sheets(const Job& job);
