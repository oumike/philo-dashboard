// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>

#include <string>

#include "moshi_proto.h"

using namespace philo::moshi;

void setUp() {}
void tearDown() {}

namespace {

JsonDocument workspacesDoc(const char* json) {
  JsonDocument filter, d;
  Agents::buildFilter(filter);
  deserializeJson(d, json, DeserializationOption::Filter(filter));
  return d;
}

const char* kTree = R"({"workspaces":{"groups":[
  {"label":"api","children":[
    {"id":"w1:t1","label":"claude","agent":"claude","agentStatus":"working","sessionId":"s1","title":"Fix tests","statusChangedAt":100},
    {"id":"w1:t2","label":"zsh","paneCount":2},
    {"id":"w1:t3","label":"codex","agent":"codex","agentStatus":"blocked","sessionId":"s3","title":"Deploy","statusChangedAt":300}]},
  {"label":"web","children":[
    {"id":"w2:t1","label":"claude","agent":"claude","agentStatus":"blocked","sessionId":"s4","statusChangedAt":200},
    {"id":"w2:t2","label":"copilot","agent":"copilot","agentStatus":"idle","sessionId":"s5","statusChangedAt":400}]}]},
  "noise":{"big":[1,2,3]}})";

}  // namespace

void test_agents_sorted_attention_first() {
  Agents a;
  TEST_ASSERT_TRUE(a.update(workspacesDoc(kTree)["workspaces"]));
  TEST_ASSERT_EQUAL(4, a.list().size());  // the shell tab is left out
  TEST_ASSERT_EQUAL(2, a.workspaceCount());
  // Blocked first (newest first), then the rest newest first.
  TEST_ASSERT_EQUAL_STRING("w1:t3", a.list()[0].id.c_str());
  TEST_ASSERT_EQUAL_STRING("w2:t1", a.list()[1].id.c_str());
  TEST_ASSERT_EQUAL_STRING("w2:t2", a.list()[2].id.c_str());
  TEST_ASSERT_EQUAL_STRING("api", a.list()[0].workspace.c_str());
  TEST_ASSERT_EQUAL(2, a.count(State::Blocked));
  // Waiting longest first.
  auto w = a.waitingOrder();
  TEST_ASSERT_EQUAL(2, w.size());
  TEST_ASSERT_EQUAL_STRING("w2:t1", a.list()[w[0]].id.c_str());
  TEST_ASSERT_FALSE(a.update(workspacesDoc(kTree)["workspaces"]));  // nothing changed
}

void test_agents_unseen_after_finishing() {
  Agents a;
  a.update(workspacesDoc(kTree)["workspaces"]);
  std::string next = kTree;
  next.replace(next.find("\"working\""), 9, "\"done\"");
  TEST_ASSERT_TRUE(a.update(workspacesDoc(next.c_str())["workspaces"]));
  const int i = a.indexOf("w1:t1");
  TEST_ASSERT_TRUE(a.list()[i].unseen);
  TEST_ASSERT_TRUE(a.markSeen("w1:t1"));
  TEST_ASSERT_FALSE(a.list()[i].unseen);
}

void test_usage_and_times() {
  TEST_ASSERT_EQUAL_INT64(1760505600, parseIsoTime("2025-10-15T05:20:00Z"));
  TEST_ASSERT_EQUAL_INT64(1760505600, parseIsoTime("2025-10-15T07:20:00.123+02:00"));
  TEST_ASSERT_EQUAL_INT64(0, parseIsoTime("soon"));
  JsonDocument filter, d;
  Usage::buildFilter(filter);
  deserializeJson(d, R"({"usage":[{"agent":"claude-code","accountLabel":"Pro","windows":[
    {"label":"5h","usedPercentage":41.6,"resetsAt":"2025-10-15T05:20:00Z"},{"label":"7d","usedPercentage":3}]}]})",
                  DeserializationOption::Filter(filter));
  Usage u;
  TEST_ASSERT_TRUE(u.update(d["usage"]));
  TEST_ASSERT_EQUAL(1, u.accounts().size());
  TEST_ASSERT_EQUAL(42, u.accounts()[0].windows[0].used);
  TEST_ASSERT_EQUAL_INT64(1760505600, u.accounts()[0].windows[0].resetsAt);
  TEST_ASSERT_FALSE(u.update(d["usage"]));
}

void test_card_approval() {
  const std::string f =
      R"({"agentStatus":{"source":"claude","session":"s3","status":"blocked","pendingApproval":
      {"actionId":"act-9","title":"Run \"rm\"","toolName":"Bash","message":"rm -rf build"},"other":"x"}})";
  Card c;
  TEST_ASSERT_FALSE(c.parse(f.c_str(), f.size(), "s4"));  // another agent's frame
  TEST_ASSERT_TRUE(c.parse(f.c_str(), f.size(), "s3"));
  TEST_ASSERT_EQUAL(int(Card::Kind::Approval), int(c.kind()));
  TEST_ASSERT_EQUAL_STRING("a:act-9", c.key().c_str());
  TEST_ASSERT_TRUE(c.blocked());
  TEST_ASSERT_TRUE(c.answerable());
  std::string body;
  TEST_ASSERT_EQUAL_STRING("/v1/approvals/answer", c.answerRequest(false, {}, body));
  TEST_ASSERT_EQUAL_STRING(R"({"source":"claude","sessionId":"s3","actionId":"act-9","decision":"deny"})",
                           body.c_str());
}

void test_card_plan_and_question() {
  const std::string plan =
      R"({"agentStatus":{"source":"claude","session":"s1","status":"blocked","planMenu":{"title":"Ready?","options":["Yes","No, keep planning"]},
      "pendingPrompt":{"kind":"plan","toolUseId":"tu1","plan":"# Plan\n1. do it"}}})";
  Card c;
  TEST_ASSERT_TRUE(c.parse(plan.c_str(), plan.size(), "s1"));
  TEST_ASSERT_EQUAL(int(Card::Kind::Plan), int(c.kind()));
  TEST_ASSERT_EQUAL(2, c.optionCount(0));
  std::string body;
  TEST_ASSERT_NULL(c.answerRequest(true, {5}, body));
  TEST_ASSERT_EQUAL_STRING("/v1/plans/answer", c.answerRequest(true, {1}, body));
  TEST_ASSERT_EQUAL_STRING(
      R"({"source":"claude","sessionId":"s1","toolUseId":"tu1","prompt":{"title":"Ready?","plan":"# Plan\n1. do it","options":["Yes","No, keep planning"],"optionIndex":1}})",
      body.c_str());

  const std::string q =
      R"({"agentStatus":{"source":"claude","session":"s1","status":"blocked","pendingPrompt":{"kind":"question","toolUseId":"tu2","questions":[
      {"header":"DB","question":"Which one?","options":[{"label":"Postgres","description":"big"},{"label":"SQLite"}]}]}}})";
  TEST_ASSERT_TRUE(c.parse(q.c_str(), q.size(), "s1"));
  TEST_ASSERT_EQUAL(int(Card::Kind::Question), int(c.kind()));
  TEST_ASSERT_EQUAL_STRING("big", c.optionDescription(0, 0));
  TEST_ASSERT_EQUAL_STRING("/v1/questions/answer", c.answerRequest(true, {1}, body));
  TEST_ASSERT_EQUAL_STRING(
      R"({"source":"claude","sessionId":"s1","toolUseId":"tu2","questions":[{"question":"Which one?","multiSelect":false,"options":["Postgres","SQLite"]}],"answers":[{"optionIndexes":[1]}]})",
      body.c_str());

  std::string multi = q;
  multi.replace(multi.find("\"header\""), 0, "\"multiSelect\":true,");
  TEST_ASSERT_TRUE(c.parse(multi.c_str(), multi.size(), "s1"));
  std::string why;
  TEST_ASSERT_FALSE(c.answerable(&why));
  TEST_ASSERT_EQUAL_STRING("Multiple choice: answer this in the terminal.", why.c_str());
  TEST_ASSERT_NULL(c.answerRequest(true, {0}, body));
}

void test_protocol_bits() {
  std::string v, err;
  TEST_ASSERT_TRUE(checkVersion(
      R"({"version":"0.4.0","capabilities":["events.watch.workspaces","events.watch.agent-status","approvals.answer"]})", v,
      err));
  TEST_ASSERT_EQUAL_STRING("0.4.0", v.c_str());
  TEST_ASSERT_FALSE(checkVersion(R"({"version":"0.3.0","capabilities":["events.watch.workspaces"]})", v, err));
  TEST_ASSERT_EQUAL_STRING("moshi-hook 0.3.0 lacks events.watch.agent-status", err.c_str());

  TEST_ASSERT_EQUAL_STRING(R"({"watch":{"workspaces":true,"usage":true}})", watchFrame("", "").c_str());
  TEST_ASSERT_EQUAL_STRING(R"({"watch":{"workspaces":true,"usage":true,"agent":{"source":"codex","session":"s3"}}})",
                           watchFrame("codex", "s3").c_str());

  std::string body;
  TEST_ASSERT_EQUAL(409, splitHttp("HTTP/1.1 409 Conflict\r\nX: y\r\n\r\n{\"error\":\"changed\"}", body));
  TEST_ASSERT_EQUAL_STRING("{\"error\":\"changed\"}", body.c_str());
  TEST_ASSERT_EQUAL(-1, splitHttp("garbage", body));

  TEST_ASSERT_EQUAL_STRING(
      "restrict,port-forwarding,permitopen=\"127.0.0.1:24543\",command=\"false\" ssh-ed25519 AAAA philo-tab5",
      authorizedKeysLine("ssh-ed25519 AAAA", "philo-tab5").c_str());
}

void test_ascii() {
  TEST_ASSERT_EQUAL_STRING("it's \"fine\" - ok... * a->b",
                           ascii("it\u2019s \u201cfine\u201d \u2013 ok\u2026 \u2022 a\u2192b").c_str());
  TEST_ASSERT_EQUAL_STRING(" Thinking", ascii("\u2733 Thinking\x01").c_str());  // spinner and control code dropped
  TEST_ASSERT_EQUAL_STRING("a b\nc", ascii("a\tb\nc").c_str());
  TEST_ASSERT_EQUAL_STRING("ab", ascii("a\xe2\x80" "b").c_str());  // a broken sequence
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_agents_sorted_attention_first);
  RUN_TEST(test_agents_unseen_after_finishing);
  RUN_TEST(test_usage_and_times);
  RUN_TEST(test_card_approval);
  RUN_TEST(test_card_plan_and_question);
  RUN_TEST(test_protocol_bits);
  RUN_TEST(test_ascii);
  return UNITY_END();
}
