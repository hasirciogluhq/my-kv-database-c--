package main

import (
	"fmt"
	"os"

	kvclient "mykvdb-go-client"
)

func main() {
	addr := "127.0.0.1:9000"
	if len(os.Args) > 1 {
		addr = os.Args[1]
	}

	client, err := kvclient.Dial(addr)
	if err != nil {
		panic(err)
	}
	defer client.Close()

	if err := client.Put("hello", "world"); err != nil {
		panic(err)
	}
	value, ok, err := client.Get("hello")
	if err != nil {
		panic(err)
	}
	fmt.Println("hello=", value, ok)
	if err := client.Delete("hello"); err != nil {
		panic(err)
	}
	_, ok, err = client.Get("hello")
	if err != nil {
		panic(err)
	}
	fmt.Println("after delete=", ok)
}
