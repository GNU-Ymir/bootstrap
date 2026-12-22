#ifndef PANIC_H_
#define PANIC_H_

/**
 * Terminate the program due to a irrecoverable error with an error message
 */
__attribute__ ((noreturn)) void _yrt_i_exc_terminate (const char * msg, const char * file, const char * func, unsigned int line);

/**
 * Print where a panic was raised, `clause` being the violated contract clause, NULL for any other panic
 */
void _yrt_i_exc_print_panic (const char* file, const char * function, unsigned int line, const char * clause);

/**
 * Raise a panic, unwound up to the innermost boundary of the thread
 * @info: terminates the program with a panic signal when the thread has no boundary, or already unwinds a panic
 */
void _yrt_exc_panic (const char* file, const char * function, unsigned int line);

/**
 * Raise a panic as `_yrt_exc_panic` does, the contract clause `clause` being violated
 */
void _yrt_exc_contract_violation (const char* file, const char * function, unsigned int line, const char * clause);

/**
 * Terminate the program with a panic signal without computing the stack trace
 */
void _yrt_exc_panic_no_trace ();

/**
 * Terminate the program with a panic signal without computing the stack trace
 */
void _yrt_i_exc_panic_seg_fault ();

#endif // PANIC_H_
