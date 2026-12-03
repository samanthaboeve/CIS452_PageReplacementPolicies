#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <linux/ptrace.h>
#include <sys/user.h>
#include <string>
#include <list>
#include <vector>

// FIFO policy function.
std::vector<bool> fifo(const std::vector<unsigned long>& pages, int num_frames) {
	// Holds result for references. True for a page fault and false for a hit.
	std::vector<bool> faults;
	// Contains the pages currently in memory.
	std::list<unsigned long> arrival;
	// Looking through each reference in the order the were made.
	for (unsigned long page : pages) {
		bool found = false;
		// Looking through each page in memory.
		for (unsigned long p : arrival) {
			// If the page is in memory break the loop.
			if (p == page) {
				found = true;
				break;
			}
		}
		
		// Making sure the found page does not trigger a page fault just because the page was found.
		if (found) {
			faults.push_back(false);
			continue;
		}

		// Getting rid of the oldests page and making room for the new one at the end of the list.
		if ((int) arrival.size() == num_frames)
			arrival.pop_front();
		arrival.push_back(page);
		// Marking reference as a page fault.
		faults.push_back(true);
	}
	return faults;
}

// LRU policy function.
std::vector<bool> lru(const std::vector<unsigned long>& pages, int num_frames) {
	std::vector<bool> faults;
	// Holds pages currently used in memmory from most to least recently used.
	std::list<unsigned long> usage;
	
	// Looking through each reference in the order they were made.
	for (unsigned long page : pages) {
		bool found = false;
		// Iterating through each page to change its postion once its found.
		for (auto it = usage.begin(); it != usage.end(); ++it) {
			// If its found moving it back to the front of the list.
			if (*it == page) {
				usage.erase(it);
				found = true;
				break;
			}
		}
			
		// Once there is a page fault removing the page at the back of the list.	
		if (!found && (int) usage.size() == num_frames)
			usage.pop_back();
		// Moving the reference page to the front and marking a page fault if the page was not found in memory.
		usage.push_front(page);
		faults.push_back(!found);
	}
	
	return faults;
}	
	
// Clock policy function.
std::vector<bool> clock_policy(const std::vector<unsigned long>& pages, int num_frames) {
	std::vector<bool> faults;
	// List of frames in memory.
	std::list<unsigned long> frames;
	// Flags of true or false if page was used recently in a certian position.
	std::vector<bool> ref_bit;
	// Index of the next frame to look for a target
	size_t idx = 0;

	// Looking through each reference in the order they were made.
	for (unsigned long page : pages) {
		bool found = false;
		// Looking through the frames of the page.
		for (size_t i = 0; i < frames.size(); i++) {
			// If the page is already in memory marking it as recently used and not a target to be removed.
			if (frames[i] == page) {
				ref_bit[i] = true;
				found = true;
				break;
			}
		}
	
		// If a page is found not marking it as a page fault.
		if (found) {
			faults.push_back(false);
			continue;
		}

	// If a page fault the page is loaded into a new frame and marked as used.
	if ((int) frames.size() < num_frames) {
		frames.push_back(page);
		ref_bit.push_back(true);
	} else {
		// No frames are open and a target is found and wraps back to the first frame.
		while  (ref_bit[idx]) {
		ref_bit[idx] = false;
		idx = (idx + 1) % frames.size();
		}
		// Replace target and moving index.
		frames[idx] = page;
		ref_bit[idx] = true;
		idx = (idx + 1) % frames.size();
	}
	// Marking a page fault.
	faults.push_back(true);
	}
	return faults;
}


// LFU policy function.
std::vector<bool> lfu(const std::vector<unsigned long>& pages, int num_frames) {
	std::vector<bool> faults;
	std::vector<unsigned long> frames;
	// Count of how many times a page in a certain frame has been loaded.
	std::vector<unsigned long> count;
	// When the page in a certain frame was loaded.
	std::vector<unsigned long> loaded_at;
	
	// Looping through each reference in the order they were made with a timestamp.
	for (unsigned long time = 0; time < pages.size(); time++) {
		unsigned long page = pages[time];
		bool found = false;
		// Looping through the frames in a page.
		for (size_t i = 0; i < frames.size(); i++) {
			// If the page is found in memory.
			if (frames[i] == page) {
				count[i]++;
				found = true;
				break;
			}
		}

	// Making sure it is not marked as a page fault.	
	if (found) {
		faults.push_back(false);
		continue;
	}
	
	// Not all frames have been used yet and load the page into an open frame.
	if ((int) frames.size() < num_frames) {
		frames.push_back(page);
		count.push_back(1);
		loaded_at.push_back(time);
	} else {
		// All frames are used and the target is the page with the smallest count starting at the first frame.
		size_t target = 0;
		// Comparing every frame to find target.
		for (size_t i = 1; i < frames.size(); i++) {
			// If found changing the target.
			if (count[i] < count[target] || (count[i] == count[target] && loaded_at[i] < loaded_at[target]))
			target = 1;
		}
		// Removing target and starting count over.
		frames[target] = page;
		count[target] = 1;
		loaded_at[target] = time;
	}
	// Marking page fault.
	faults.push_back(true);
	}
	return faults;
}



int main(int argc, char* argv[]) {
	std::string policy_name;
	// Default number of pages to allocate.
	int num_frames = 10;
	bool verbose = false;
	bool quiet = false;
	// Setting the index of command to start looking.
	int cmd_idx = 1;
	
	// Continue going through the arugments as long it starts with a dash.
	while (cmd_idx < argc && argv[cmd_idx][0] == '-') {
		std::string opt = argv[cmd_idx];
		// Making sure -p is followed by a policy name.
		if (opt == "-p" && cmd_idx + 1 < argc)
			policy_name = argv[++cmd_idx];
		// Converting the text input to an integer.
		else if (opt == "-n" && cmd_idx + 1 < argc)
			num_frames = std::atoi(argv[++cmd_idx]);
		// Setting verbose output.
		else if (opt == "-v")
			verbose = true;
		// Turning on quiet mode.
		else if (opt == "-q")
			quiet = true;
		cmd_idx++;
	}		

	
	pid_t ch_pid = fork();
	if (ch_pid == 0) {
		// Tell parent process to trace this process.
		ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
		raise(SIGSTOP); // stop myself so the parent can start tracing.
		// Accepting flags and exectuables from the command line.
		execvp(argv[cmd_idx], &argv[cmd_idx]);
		exit(1);
	} else {
		// Holding a copy of child registers.
		user_regs_struct regs;
		// Wait for the child to stop before starting to trace its system calls.
		int status;
		// Addresses of instructions and page numbers of addresses.
		std::vector<unsigned long> addresses;
		std::vector<unsigned long> pages;		
		wait(&status);
		
		// Running only one instruction at a time.
		ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
		while(true) {
			pid_t who = wait(&status);
		}
		// Stopped when no more instructions to run or stopped by a signal.
		if (WIFEXITED(status) || WIFSIGNALED(status)) break;

		// Getting the registers of the child.
		if (ptrace((__ptrace_request) PTRACE_GETREGS, ch_pid, nullptr, &regs) == -1) {
			perror("After PTRACE_GETREGS");
			break;
		}
		// Holding the address of the instruction about to be executed.
		unsigned long mem_addr = regs.rip;
		// Shifting the address to the right to ge the page number.
		unsigned long page_num = mem_addr >> PAGE_SHIFT;
		// Saving the address and the page number.
		addresses.push_back(mem_addr);
		pages.push_back(page_num);
		// Child stops if a signal was sent or 0 if no signal.
		int sig = WSTOPSIG(status) == SIGTRAP ? 0 : WSTOPSIG(status);
		// Continues on to the next instruction in the child.
		ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, (void *), (long) sig);
	}
	
	// Running the policy typed into the command line.	 	
	std::vector<bool> faults;
	if (policy_name == "fifo")
		faults = fifo(pages, num_frames);
	
	else if (policy_name == "lru")
		faults = lru(pages, num_frames);
	
	else if (policy_name == "clock")
		faults = clock_policy(pages, num_frames);
	else
		faults = lfu(pages, num_frames);
	
	// Progress of simulation to set up the printing of the results.
	unsigned long pgfault = 0;
	for (size_t i = 0; i < pages.size(); i ++) {
		unsigned long mref = i + 1;
		unsigned long mem_addr = addresses[i];
		unsigned long pg_num = pages[i];
		
		// Adding to page fault count and printing results if in quiet mode.
		if (faults[i]) {
			pgfault++;
			if (quiet)
				std::printf("Page Fault #%lu at %lx\n", pgfault, pg_num);
		}
		
		// Printing if in normal or verbose mode.
		if (!quiet) {
			if (i == 0 || pg_num != pages[i-1])
				std::printf("[%lu/%lu] at: %lx Page: %lx\n", mref, pgfault, mem_addr, pg_num);
			else if (verbose)
				std::printf("[%lu/%lu] at: %lx", mref, pgfault, mem_addr);
			}
		}
		// Printing summary of simulation.
		std::printf("\nPage Allocation: %d, RefCount: %lu, Page Faults: %lu (%.4f%%)\n", num_frames, (unsigned long) pages.size(), pgfault, pages.size() ? 100.0 * pgfault / pages.size() : 0.0);
	}
	return 0;
}
