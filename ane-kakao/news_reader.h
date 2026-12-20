#ifndef WF_NEWS_READER_H
#define WF_NEWS_READER_H

/*
 * Opens a lightweight, native Win32 reader window for static Reflipped /game/...
 * HTML pages (news, summon odds, events, help, community, terms, privacy).
 * Runs its own UI thread and fetches pages asynchronously over WinHTTP.
 * Returns 1 if the request was accepted/dispatched, 0 on fatal error.
 */
int wf_news_reader_open(const char *url);

#endif
