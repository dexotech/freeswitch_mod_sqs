#ifndef SQS_HELPER_H
#define SQS_HELPER_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	AWS_DEST_SQS = 0,
	AWS_DEST_SNS
} aws_destination_t;

typedef struct AwsConfig {
	aws_destination_t destination;
	char* queue_url;
	char* topic_arn;
	char* access_key_id;
	char* secret_key;
} aws_config_t;

typedef struct SqsMessage {
	char* body;
	char* message_group_id;
	char* message_deduplication_id;
	/* SNS-only fields; ignored by send_message_to_sqs.
	 * subject is owned by the caller (freed after publish).
	 * switch_name / event_name are borrowed and must remain valid for the call. */
	char* subject;
	const char* switch_name;
	const char* event_name;
} sqs_message_t;

void initialize_aws_sdk();
void shutdown_aws_sdk();
int send_message_to_sqs(const aws_config_t* config, const sqs_message_t* msg, char** error_message);
int publish_message_to_sns(const aws_config_t* config, const sqs_message_t* msg, char** error_message);

#ifdef __cplusplus
}
#endif

#endif // SQS_HELPER_H
