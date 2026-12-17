#include "job.hpp"

bool valid_job(const Job& job) {
    const bool valid_pages = job.pages >= 1 && job.pages <= 100;
    const bool valid_copies = job.copies >= 1 && job.copies <= 50;
    return valid_pages && valid_copies;
}

int required_sheets(const Job& job) {
    const int total_pages = job.pages * job.copies;
    return job.duplex ? (total_pages + 1) / 2 : total_pages;
}
