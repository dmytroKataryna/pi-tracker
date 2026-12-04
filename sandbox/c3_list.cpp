// C3. Розвернути однозв'язний список. Знайти в ньому цикл (два вказівники).
//
// Node — як у Kotlin: class Node(val value: Int, var next: Node?)
//
// 1) reverse(head): розвернути список НА МІСЦІ (міняти next, нових вузлів не
// створювати),
//    повернути нову голову. Пам'ять — O(1), без рекурсії (пам'ятаєте
//    переповнення стека з B7).
// 2) hasCycle(head): чи є в списку цикл (останній вузол вказує назад на якийсь
// вузол).
//    Можна спершу через std::unordered_set, але фінальний варіант — O(1)
//    пам'яті: два вказівники.
//
// Вузли в тестах живуть у std::vector<Node> — new / delete не потрібні.
//
// Збірка і запуск (Mac):
//   clang++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined
//   sandbox/c3_list.cpp -o build/c3_list && build/c3_list
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <string>
#include <vector>

struct Node {
  int value;
  Node *next;
};

Node *reverse(Node *head) {
  Node *cur = head;
  if (cur == nullptr) {
    return cur;
  }

  Node *prev = nullptr;

  while (cur != nullptr) {
    Node *temp = cur->next;
    cur->next = prev;
    prev = cur;
    cur = temp;
  }

  return prev;
}

bool hasCycle(const Node *head) {
  if (head == nullptr) {
    return false;
  }
  Node *slow = head->next;
  if (head->next == nullptr) {
    return false;
  }
  if (head->next->next == nullptr) {
    return false;
  }
  Node *fast = head->next->next;

  while (slow != fast && fast != nullptr) {
    slow = slow->next;
    if (slow == nullptr) {
      return false;
    }
    if (fast->next == nullptr) {
      return false;
    }
    fast = fast->next->next;
    if (fast == nullptr) {
      return false;
    }
  }

  return true;
}

// ---------- тести (не змінювати) ----------
// Створює вузли зі значеннями values і зв'язує їх: 1 -> 2 -> ... -> nullptr
std::vector<Node> makeList(std::initializer_list<int> values) {
  std::vector<Node> nodes;
  for (int v : values)
    nodes.push_back({v, nullptr});
  for (std::size_t i = 0; i + 1 < nodes.size(); ++i)
    nodes[i].next = &nodes[i + 1];
  return nodes;
}
Node *headOf(std::vector<Node> &nodes) {
  return nodes.empty() ? nullptr : &nodes[0];
}
std::string toString(const Node *head) {
  std::string s;
  for (int i = 0; head != nullptr && i < 20; ++i, head = head->next)
    s += std::to_string(head->value) + " -> ";
  return s + (head == nullptr ? "null" : "...");
}
int main() {
  int failed = 0, total = 0;
  auto check = [&](const char *what, const std::string &got,
                   const std::string &expected) {
    ++total;
    bool ok = got == expected;
    if (!ok)
      ++failed;
    std::printf("%-34s %-28s %s\n", what, got.c_str(),
                ok ? "" : ("<-- FAIL, expected " + expected).c_str());
  };

  {
    auto n = makeList({});
    check("reverse {}", toString(reverse(headOf(n))), "null");
  }
  {
    auto n = makeList({1});
    check("reverse {1}", toString(reverse(headOf(n))), "1 -> null");
  }
  {
    auto n = makeList({1, 2});
    check("reverse {1,2}", toString(reverse(headOf(n))), "2 -> 1 -> null");
  }
  {
    auto n = makeList({1, 2, 3, 4, 5});
    check("reverse {1..5}", toString(reverse(headOf(n))),
          "5 -> 4 -> 3 -> 2 -> 1 -> null");
  }
  {
    auto n = makeList({1, 2, 3});
    Node *h = reverse(reverse(headOf(n)));
    check("reverse twice {1,2,3}", toString(h), "1 -> 2 -> 3 -> null");
  }

  auto yesNo = [](bool b) { return std::string(b ? "cycle" : "no cycle"); };
  {
    auto n = makeList({});
    check("hasCycle {}", yesNo(hasCycle(headOf(n))), "no cycle");
  }
  {
    auto n = makeList({1});
    check("hasCycle {1}", yesNo(hasCycle(headOf(n))), "no cycle");
  }
  {
    auto n = makeList({1, 2, 3, 4});
    check("hasCycle {1..4}", yesNo(hasCycle(headOf(n))), "no cycle");
  }
  {
    auto n = makeList({1});
    n[0].next = &n[0];
    check("hasCycle 1 -> 1", yesNo(hasCycle(headOf(n))), "cycle");
  }
  {
    auto n = makeList({1, 2});
    n[1].next = &n[0];
    check("hasCycle 1 -> 2 -> 1", yesNo(hasCycle(headOf(n))), "cycle");
  }
  {
    auto n = makeList({1, 2, 3, 4, 5});
    n[4].next = &n[2];
    check("hasCycle 1..5, 5 -> 3", yesNo(hasCycle(headOf(n))), "cycle");
  }
  {
    auto n = makeList({1, 2, 3, 4, 5, 6});
    n[5].next = &n[0];
    check("hasCycle 1..6, 6 -> 1", yesNo(hasCycle(headOf(n))), "cycle");
  }

  std::printf("\n%d / %d passed\n", total - failed, total);
  return failed == 0 ? 0 : 1;
}

const Node *middle(Node *head) { 
    Node *reversed = reverse(head); 

    Node* oneSide = head;
    Node* secondSide = reversed;
    
    while (oneSide != reversed) {
        oneSide = oneSide->next;
        secondSide = secondSide->next;
    }
}