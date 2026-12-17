#include "job.hpp"

bool valid_job(const Job& job) {
    const bool valid_pages = job.pages >= 1 && job.pages <= 100;
    const bool valid_copies = job.copies >= 1 && job.copies <= 50;
    return valid_pages && valid_copies;
}

int required_sheets(const Job& job) {
    const int sheets_per_copy = job.duplex ? (job.pages + 1) / 2 : job.pages;
    return sheets_per_copy * job.copies;
}
