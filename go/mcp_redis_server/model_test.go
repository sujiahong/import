package main

import (
	"context"
	"encoding/json"
	"fmt"
	"sync"
	"testing"
)

type modelStore struct {
	mu   sync.Mutex
	data map[string][]byte
}

func (s *modelStore) Do(cmd string, args ...interface{}) (interface{}, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	key := args[0].(string)
	switch cmd {
	case "GET":
		return s.data[key], nil
	case "SET":
		s.data[key] = args[1].([]byte)
		return nil, nil
	}
	return nil, fmt.Errorf("unexpected command: %s", cmd)
}

func TestLocalOnlyAndRestoredModel(t *testing.T) {
	if _, err := NewMCPServer(":8080", "", 0); err == nil {
		t.Fatal("accepted wildcard listener")
	}
	store := &modelStore{data: map[string][]byte{"model_ctx:restored": []byte(`{"id":"restored","model_name":"test"}`)}}
	s := &MCPServer{redisClient: store, handlers: map[string]HandlerFunc{}, modelContext: map[string][]byte{}, ctx: context.Background()}
	s.registerHandlers()
	if _, ok := s.handlers["redis.command"]; ok {
		t.Fatal("generic Redis handler registered")
	}
	call := func(method string, args map[string]interface{}) {
		args["context_id"] = "restored"
		data, _ := json.Marshal(args)
		if res := s.handleRequest(MCPRequest{Method: method, Params: data}); res.Error != "" {
			t.Errorf("%s: %s", method, res.Error)
		}
	}
	call("model.infer", map[string]interface{}{"input": "hello"})
	var wg sync.WaitGroup
	for i := 0; i < 16; i++ {
		wg.Add(1)
		go func(i int) {
			defer wg.Done()
			key := fmt.Sprint(i)
			call("context.set", map[string]interface{}{"key": key, "value": i})
			call("context.get", map[string]interface{}{"key": key})
		}(i)
	}
	wg.Wait()
	var model ModelContext
	if err := json.Unmarshal(store.data["model_ctx:restored"], &model); err != nil {
		t.Fatal(err)
	}
	if len(model.ContextData) != 18 || model.ContextData["last_input"] != "hello" {
		t.Fatalf("incomplete persisted context: %v", model.ContextData)
	}
}
