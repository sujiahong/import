package su_kafka

import (
	"context"
	"errors"
	"testing"
	"time"

	"github.com/IBM/sarama"
	"go.local/su_util"
)

func TestPartitionResumeWaitsForOutstandingWork(t *testing.T) {
	kc := &KafkaConsumer{ctx: context.Background(), pool: su_util.NewGoPool(2, 4)}
	defer kc.pool.StopAndDrain(time.Second)
	first, release, later := make(chan struct{}), make(chan struct{}), make(chan struct{})
	kc.messageFunc = func(_ context.Context, msg *sarama.ConsumerMessage) error {
		if msg.Offset == 11 {
			close(first)
			<-release
			return errors.New("not processed")
		}
		close(later)
		return nil
	}
	pc := newFakePartitionConsumer()
	cursor := int64(11)
	ended := make(chan bool, 1)
	go func() { ended <- kc.consumePartitionMessages(pc, 0, &cursor) }()
	pc.messages <- &sarama.ConsumerMessage{Offset: 11}
	<-first
	pc.messages <- &sarama.ConsumerMessage{Offset: 14}
	<-later
	close(pc.messages)
	close(release)
	if retry := <-ended; !retry || cursor != 11 {
		t.Fatalf("retry=%v cursor=%d, want earliest failure 11", retry, cursor)
	}
}

func TestEmptySessionKeepsStartingOffset(t *testing.T) {
	kc := &KafkaConsumer{ctx: context.Background()}
	pc := newFakePartitionConsumer()
	close(pc.messages)
	cursor := int64(42)
	if !kc.consumePartitionMessages(pc, 0, &cursor) || cursor != 42 {
		t.Fatalf("lost initial offset: %d", cursor)
	}
}
